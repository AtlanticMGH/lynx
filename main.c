#include "shell_builtins.h"

void command_loop();
char **build_argv(t_token *tokens);
char *sh_read_line();
char **sh_split_line(char *line);
int sh_launch(char **args);
int sh_execute(char **args);
static int get_operator(const char *p, t_toktype *type);
static t_token *push_token(t_token *tokens, int *count, int *bufsize, t_toktype type, char *str);
t_token *tokenizer(char *string);
static bool is_delim(char c);

t_command *parse(t_token *tokens);
int execute_pipeline(t_command *first_command);
void free_commands(t_command *command);
static int count_tokens(t_token *tokens);
static t_command *new_command(void);
static char **new_args(int token_count);
static void append_redirection(t_command *command, t_toktype type, char *target);
static bool is_builtin(const char *name);
static int apply_redirections(t_redirection *redirection);

void redraw(char *buffer, int position);

Stack *backwardsStack;
Stack *forwardsStack;

int main(){

    //create stacks for backwardsCmds and forwardsCmds
    backwardsStack = createStack(128);
    forwardsStack = createStack(128);


    //load config
    //set_prompt("[test@arch]$");
    char tmpl[128];
    if(getPromptConfig(tmpl, sizeof tmpl) != 0)
        snprintf(tmpl, sizeof tmpl, "[\\u@\\d]$");

    char *prompt = expandPrompt(tmpl);
    set_prompt(prompt);
    free(prompt);

    //run command loop
    command_loop();
    //perform shutdown/cleanup


    return 1;
}



void command_loop(){
    //loop until exit command is given
    char *line;
    t_token *tokens;
    //start at 1, so an unclosed quote (tokens == NULL) doesnt end the shell
    int status = 1;

    do{
        printf("%s ", get_prompt());
        //get user input
        //parse input
        //execute command
        line = sh_read_line();
        tokens = tokenizer(line);

        if(tokens){
            //group tokens into commands and redirections
            t_command *commands = parse(tokens);
            if(commands){
                //execute command or pipeline
                status = execute_pipeline(commands);
                free_commands(commands);
            }
        }

        free(line);
        free(tokens);
    } while(status);
}

#define RL_BUFSIZE 1024
char *sh_read_line(void){
    int bufsize = RL_BUFSIZE;
    int position = 0; //cursor
    int length = 0;
    char *buffer = malloc(bufsize);
    //int for checking for EOF
    int c;

    if(!buffer){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }
    //without: buffer[0] contains trash
    buffer[0] = '\0';

    //turn off canonical mode and echo while reading, orig is restored after the loop
    struct termios orig, raw;
    tcgetattr(STDIN_FILENO, &orig);
    raw = orig;
    raw.c_lflag &=  ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    char tmp[1024];
    while(1){
        //read char
        c = getchar();

        //if EOF, terminate the string, finish the line and save it to history
        if(c == EOF || c == '\n'){
            buffer[length] = '\0';
            putchar('\n');

            //move everything from forwards back to backwards so the order is right
            while(!isStackEmpty(forwardsStack)){
                popStack(forwardsStack, tmp);
                pushStack(backwardsStack, tmp);
            }
            //save the entered line, but not empty ones
            if(buffer[0] != '\0')
                pushStack(backwardsStack, buffer);

            break;
        } else if(c == 127 || c == '\b'){ //backspace, echo is off so we have to erase the char ourselves
            if(position > 0){
                //if cursor is in the middle and one char is deleted the rest of the line has to move left
                memmove(buffer+position-1, buffer+position, length-position+1);
                position--;
                length--;
                redraw(buffer, position);
            }
            continue;
        } else if(c == 27){ //escape sequence, arrow keys send ESC [ A/B/C/D
            int c1 = getchar();
            int c2 = getchar();
            //only up and down are handled
            if(c1 == '[' && (c2 == 'A' || c2 == 'B')){
                buffer[length] = '\0';
                //up goes back in history, down goes forward
                char *res = (c2 == 'A')
                    ? commandBack(backwardsStack, forwardsStack, buffer)
                    : commandForward(backwardsStack, forwardsStack, buffer);

                //only redraw if the stack was not empty
                if(res != buffer){
                    int newlen = strlen(res);
                    if(newlen>=bufsize){
                        //if earlier line longer than bufsize, make bufsize bigger
                        while(newlen >= bufsize) bufsize += RL_BUFSIZE;
                        char *nb = realloc(buffer, bufsize);
                        if(!nb){
                            fprintf(stderr, "sh: allocation error\n");
                            exit(EXIT_FAILURE);
                        }
                        buffer = nb;
                    }
                    strcpy(buffer, res);
                    length = position = newlen;
                    redraw(buffer, position);
                }
            } else if (c1 == '[' && (c2 == 'C' || c2 == 'D')) { //arrow keys left/right
                if (c2 == 'C' && position < length) position++;
                if (c2 == 'D' && position > 0) position--;
                redraw(buffer, position);
            }
            continue;
        } else {
            //if new char and \0 dont fit in bufsize make bufsize bigger
            if(length+2>bufsize){
                bufsize += RL_BUFSIZE;
                char *nb = realloc(buffer, bufsize);
                if(!nb){
                    fprintf(stderr, "sh: allocation error\n");
                    exit(EXIT_FAILURE);
                }
                buffer = nb;
            }
            //if cursor is in the middle and a char is entered the rest of the line has to move right
            memmove(buffer + position + 1, buffer + position, length - position + 1);
            buffer[position] = c;
            position++;
            length++;
            redraw(buffer, position);
        }
    }
    //restore terminal so child processes get a normal one
    tcsetattr(STDIN_FILENO, TCSANOW, &orig);
    return buffer;
}



#define SH_TOK_BUFSIZE 64
#define SH_TOKEN_DELIM " \t\r\n\a"
char **sh_split_line(char *line){
    int bufsize = SH_TOK_BUFSIZE, position = 0;
    char **tokens = malloc(bufsize * sizeof(char*));
    char *token;

    if(!tokens){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }

    token = strtok(line, SH_TOKEN_DELIM);
    while(token != NULL){
        tokens[position] = token;
        position++;

        if(position>=bufsize){
            bufsize += SH_TOK_BUFSIZE;
            tokens = realloc(tokens, bufsize * sizeof(char*));
            if(!tokens){
                fprintf(stderr, "sh: allocation error\n");
                exit(EXIT_FAILURE);
            }
        }

        token = strtok(NULL, SH_TOKEN_DELIM);
    }
    tokens[position] = NULL;
    return tokens;
}

static t_token *push_token(t_token *tokens, int *count, int *bufsize, t_toktype type, char *str){
    tokens[*count].type = type;
    tokens[*count].str = str;
    (*count)++;

    if(*count >= *bufsize){
        *bufsize += SH_TOK_BUFSIZE;
        t_token *tmp = realloc(tokens, *bufsize * sizeof(t_token));
        if(!tmp){
            fprintf(stderr, "sh: allocation error\n");
            exit(EXIT_FAILURE);
        }
        tokens = tmp;
    }
    return tokens;
}

static int get_operator(const char *p, t_toktype *type){
    if(p[0] == '>' && p[1] == '>') { *type = TOK_APPEND; return 2; }
    if(p[0] == '<' && p[1] == '<') { *type = TOK_HEREDOC; return 2; }
    if(p[0] == '>') { *type = TOK_REDIR_OUT; return 1; }
    if(p[0] == '<') { *type = TOK_REDIR_IN; return 1; }
    if(p[0] == '|') { *type = TOK_PIPE; return 1; }
    return 0;
}

t_token *tokenizer(char *string){
    int bufsize = SH_TOK_BUFSIZE;
    int count = 0;
    bool in_quotes = false;
    char *token = NULL;

    t_token *tokens = malloc(bufsize * sizeof(t_token));
    if(!tokens){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }

    for(char *p = string; *p != '\0'; p++){
        t_toktype op_type;
        int op_len = in_quotes ? 0 : get_operator(p, &op_type);
        if(op_len){
            if(token){
                *p = '\0';
                tokens = push_token(tokens, &count, &bufsize, TOK_WORD, token);
                token = NULL;
            }
            tokens = push_token(tokens, &count, &bufsize, op_type, NULL);
            p += op_len-1;
            continue;
        }

        bool is_quote = (*p == '"');
        bool is_separator = in_quotes ? is_quote : (is_quote || is_delim(*p));

        if(is_separator){
            if(token){
                *p = '\0';
                tokens = push_token(tokens, &count, &bufsize, TOK_WORD, token);
                token = NULL;
            }

            in_quotes = is_quote && !in_quotes;

            if(in_quotes){
                token = p + 1;
            }
        }
        else if(!in_quotes && !token){
            token = p;
        }
    }

    if(in_quotes){
        fprintf(stderr, "sh: unclosed quote\n");
        free(tokens);
        return NULL;
    }

    if(token){
        tokens = push_token(tokens, &count, &bufsize, TOK_WORD, token);
    }

    tokens[count].type = TOK_END;
    tokens[count].str  = NULL;
    return tokens;
}

static bool is_delim(char c){
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}


int sh_launch(char **args){
    pid_t pid, wpid;
    int status;

    pid = fork();
    if(pid == 0){
        //child process
        if(execvp(args[0], args) == -1){
            perror("sh");
        }
        exit(EXIT_FAILURE);
    } else if(pid<0){
        //error forking
        perror("sh");
    } else {
      //parent process
      do {
          wpid = waitpid(pid, &status, WUNTRACED);
      } while (!WIFEXITED(status) && !WIFSIGNALED(status));
    }

    return 1;
}



int sh_execute(char **args){
    if(args[0] == NULL){
        //empty commands was entered
        return 1;
    }

    for(int i = 0; i<sh_num_builtins(); i++){
        if(strcmp(args[0], builtin_str[i]) == 0){
            return (*builtin_func[i])(args);
        }
    }
    return sh_launch(args);
}

//parser for pipelining

//counts tokens until TOK_END
static int count_tokens(t_token *tokens){
    int count = 0;
    while(tokens[count].type != TOK_END)
        count++;
    return count;
}

//zeroed command, so args, redirections and next start as NULL
static t_command *new_command(void){
    t_command *command = calloc(1, sizeof(t_command));
    if(!command){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }
    return command;
}

//token_count is the upper bound for the words of one command; +1 for NULL
static char **new_args(int token_count){
    char **args = malloc((token_count + 1) * sizeof(char *));
    if(!args){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }
    return args;
}

//appends a redirection at the end of the list, so they are applied in the order they were typed
static void append_redirection(t_command *command, t_toktype type, char *target){
    t_redirection *redirection = calloc(1, sizeof(t_redirection));
    if(!redirection){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }
    redirection->type = type;
    redirection->target = target;

    //walk to the empty next pointer at the end of the list
    t_redirection **next_slot = &command->redirections;
    while(*next_slot)
        next_slot = &(*next_slot)->next;
    *next_slot = redirection;
}

t_command *parse(t_token *tokens){
    int token_count = count_tokens(tokens);
    t_command *first_command = new_command();
    t_command *current_command = first_command;

    char **args = new_args(token_count);
    int arg_count = 0;

    for(int i = 0; tokens[i].type != TOK_END; i++){
        t_toktype token_type = tokens[i].type;

        if(token_type == TOK_WORD){
            //normal word, belongs to the current command
            args[arg_count++] = tokens[i].str;
        }
        else if(token_type == TOK_PIPE){
            //a pipe needs something in front of it: a word or at least a redirection
            bool has_redirection = (current_command->redirections != NULL);
            if(arg_count == 0 && !has_redirection){
                fprintf(stderr, "sh: syntax error near '|'\n");
                free(args);
                free_commands(first_command);
                return NULL;
            }
            //finish current command and start the next one
            args[arg_count] = NULL;
            current_command->args = args;

            args = new_args(token_count);
            arg_count = 0;
            current_command->next = new_command();
            current_command = current_command->next;
        }
        else{   //<, >, >>, <<
            //the next token must be the file name
            if(tokens[i + 1].type != TOK_WORD){
                fprintf(stderr, "sh: syntax error: expected file after redirection\n");
                free(args);
                free_commands(first_command);
                return NULL;
            }
            append_redirection(current_command, token_type, tokens[i + 1].str);
            //skip the file name, it is not an argument
            i++;
        }
    }

    //line ended after a pipe, e.g. "ls |"
    bool ends_with_pipe = (arg_count == 0
                           && current_command->redirections == NULL
                           && current_command != first_command);
    if(ends_with_pipe){
        fprintf(stderr, "sh: syntax error: unexpected end after '|'\n");
        free(args);
        free_commands(first_command);
        return NULL;
    }

    //finish the last command
    args[arg_count] = NULL;
    current_command->args = args;
    return first_command;
}

void free_commands(t_command *command){
    while(command){
        t_command *next_command = command->next;

        //free the redirection list of this command
        t_redirection *redirection = command->redirections;
        while(redirection){
            t_redirection *next_redirection = redirection->next;
            free(redirection);
            redirection = next_redirection;
        }
        //only free the array, the strings belong to line
        free(command->args);
        free(command);
        command = next_command;
    }
}

//executor for pipelining

static bool is_builtin(const char *name){
    for(int i = 0; i < sh_num_builtins(); i++){
        if(strcmp(name, builtin_str[i]) == 0)
            return true;
    }
    return false;
}

//opens the files and replaces stdin/stdout, only called in the child process
static int apply_redirections(t_redirection *redirection){
    for(; redirection; redirection = redirection->next){
        int file_fd;
        //everything except < writes to stdout
        int target_fd = STDOUT_FILENO;

        if(redirection->type == TOK_REDIR_IN){
            file_fd = open(redirection->target, O_RDONLY);
            target_fd = STDIN_FILENO;
        }
        else if(redirection->type == TOK_REDIR_OUT)
            //> overwrites the file
            file_fd = open(redirection->target, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        else if(redirection->type == TOK_APPEND)
            //>> appends to the file
            file_fd = open(redirection->target, O_WRONLY | O_CREAT | O_APPEND, 0644);
        else
            continue;   //heredoc comes later

        if(file_fd < 0){
            perror(redirection->target);
            return -1;
        }
        //stdin/stdout now point to the file, the original fd is not needed anymore
        dup2(file_fd, target_fd);
        close(file_fd);
    }
    return 0;
}

int execute_pipeline(t_command *first_command){
    bool is_single_command = !first_command->next && !first_command->redirections;

    if(is_single_command){
        //empty command was entered
        if(!first_command->args[0])
            return 1;
        //builtins have to run in the parent, otherwise cd/exit/chprmt would have no effect on the shell
        if(is_builtin(first_command->args[0]))
            return sh_execute(first_command->args);
    }

    //read end of the previous pipe, -1 for the first command
    int previous_read_fd = -1;

    for(t_command *command = first_command; command; command = command->next){
        int pipe_fds[2] = {-1, -1};
        bool has_next = (command->next != NULL);

        //only create a pipe when another command follows
        if(has_next && pipe(pipe_fds) < 0){
            perror("sh");
            break;
        }

        pid_t pid = fork();
        if(pid < 0){
            //error forking
            perror("sh");
            break;
        }
        if(pid == 0){
            //child process
            //read from the previous command
            if(previous_read_fd != -1){
                dup2(previous_read_fd, STDIN_FILENO);
                close(previous_read_fd);
            }
            //write into the pipe to the next command, close both ends afterwards
            //otherwise the reader never gets EOF
            if(has_next){
                dup2(pipe_fds[1], STDOUT_FILENO);
                close(pipe_fds[0]);
                close(pipe_fds[1]);
            }
            //files win over pipes, e.g. "ls > file | wc" writes into file
            if(apply_redirections(command->redirections) < 0)
                _exit(1);
            //only redirections, nothing to run
            if(!command->args[0])
                _exit(0);

            //builtin inside a pipeline runs in the child
            for(int i = 0; i < sh_num_builtins(); i++){
                if(strcmp(command->args[0], builtin_str[i]) == 0){
                    builtin_func[i](command->args);
                    //_exit does not flush stdio, without this the output is lost in a pipe
                    fflush(stdout);
                    _exit(0);
                }
            }

            execvp(command->args[0], command->args);
            //only reached if exec failed
            perror(command->args[0]);
            _exit(127);
        }

        //parent process
        //the child has its own copy, so close ours
        if(previous_read_fd != -1)
            close(previous_read_fd);
        if(has_next){
            close(pipe_fds[1]);
            //next command reads from here
            previous_read_fd = pipe_fds[0];
        }
    }

    //loop was left early with break, dont leak the fd
    if(previous_read_fd != -1)
        close(previous_read_fd);

    //wait for all children
    while(wait(NULL) > 0);
    return 1;
}

void redraw(char *buffer, int position){
    printf("\r\033[K%s %s", get_prompt(), buffer);
    int len = strlen(buffer);
    if(len - position > 0)
        printf("\033[%dD", len - position);
    fflush(stdout);
}