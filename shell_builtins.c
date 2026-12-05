#include "shell_builtins.h"
#include "lynx_util.h"

static char *sh_prompt = NULL;

//list of builtin commands followed by their functions
char *builtin_str[] = {
    "cd",
    "help",
    "exit",
    "chprmt"
};

int (*builtin_func[]) (char **) = {
    &sh_cd,
    &sh_help,
    &sh_exit,
    &sh_chprmt,
};

int sh_num_builtins(){
    return sizeof(builtin_str) / sizeof(char *);
}

//builtin function implementation
int sh_cd(char **args)
{
  if (args[1] == NULL) {
    fprintf(stderr, "sh: expected argument to \"cd\"\n");
  } else {
    if (chdir(args[1]) != 0) {
      perror("sh");
    }
    updatePrompt();
  }
  return 1;
}

int sh_help(char **args){
    printf("Type program names and arguments, and hit enter.\n");
    printf("The following are built in:\n");

    for (int i = 0; i < sh_num_builtins(); i++) {
    printf("  %s\n", builtin_str[i]);
    }

    printf("Use the man command for information on other programs.\n");
    return 1;
}

int sh_exit(char **args)
{
  return 0;
}

int sh_chprmt(char **args){
    if (args[1] == NULL) {
      fprintf(stderr, "sh: expected argument to \"chprmt\"\n");
    } else if(strcmp(args[1], "--help") == 0){
        printf("chprmt:   chprmt changes the shell prompt lynx uses."
               "\n          By default the prompt is saved at \"$HOME/.config/lynx/config\""
               "\n          The config location may be changable in the future"
               "\n          The options for the prompt are:"
               "\n                  \\u: username of current user"
               "\n                  \\d: distribution name if findable, otherwise \"linux\""
               "\n                  \\w: current working directory"
               "\n          Planned for the future:"
               "\n                  \\A: current time"
               "\n          Example usage:"
               "\n                  chprmt \"[\\u@\\d \\w]$"
               "\n          Options:"
               "\n                  --help:"
               "\n                          shows this message"
               "\n"
        );
    } else {
        //printf("%s\n",args[1]);
        if(writePrompt(args[1])!=0){
            perror("sh");
            return -1;
        }
        char tmpl[128];
        if(getPromptConfig(tmpl, sizeof tmpl) != 0)
            snprintf(tmpl, sizeof tmpl, "[\\u@\\d]$");

        char *prompt = expandPrompt(tmpl);
        set_prompt(prompt);
        free(prompt);
    }
    return 1;
}

int set_prompt(char *arg){
    //get length of new prompt; +1 for '\0'
    size_t len = strlen(arg)+1;
    //change sh_prompt size to len and save in tmp
    char *tmp = realloc(sh_prompt, len);
    if(!tmp){
        perror("sh");
        return -1;
    }

    //copy memory from arg to tmp
    // set sh_prompt to tmp
    memcpy(tmp, arg, len);
    sh_prompt = tmp;
    return 1;
}

char *get_prompt(){
    return sh_prompt;
}

int writePrompt(char *newPrompt){
    char path[256];

    char *home = getHomePath();
    if(home == NULL) return -1;
    snprintf(path, sizeof path, "%s/.config/lynx/config", home);

    char tmpPath[256];

    snprintf(tmpPath, sizeof tmpPath, "%s/.config/lynx/config", home);

    FILE *in = fopen(path, "r");
    if(!in){
        perror("sh");
        return -1;
    }

    FILE *out = fopen(tmpPath, "w");
    if(!out){
        perror("sh");
        fclose(in);
        return -1;
    }

    char buf[256];
    snprintf(buf, sizeof buf, "prompt=\"%s\"\n", newPrompt);
    fputs(buf, out);

    char line[256];
    while(fgets(line, sizeof line, in)){
        while(fgets(line, sizeof line, in)){
            if(strncmp(line, "prompt=", 7) == 0)
                fputs("prompt=\"[\\u@\\d]# \"\n", out);
            else
                fputs(line, out);
        }
    }


    fclose(in);
    if(fclose(out) != 0){
        perror("sh");
        remove(tmpPath);
        return -1;
    }

    //replace original file with temp file
    if(rename(tmpPath, path) != 0){
        perror("sh");
        remove(tmpPath);
        return -1;
    }
    return 0;
}

void updatePrompt(){
    char tmpl[128];
    if(getPromptConfig(tmpl, sizeof tmpl) != 0)
        snprintf(tmpl, sizeof tmpl, "[\\u@\\d]$");

    char *prompt = expandPrompt(tmpl);
    set_prompt(prompt);
    free(prompt);
}

char *commandBack(Stack *backwardsStack, Stack *forwardsStack, char *cmd){
    static char out[1024];
    if(popStack(backwardsStack, out) != 0) return cmd;
    pushStack(forwardsStack, cmd);
    return out;
}

char *commandForward(Stack *backwardsStack, Stack *forwardsStack, char *cmd){
    static char out[1024];
    if(popStack(forwardsStack, out) != 0) return cmd;
    pushStack(backwardsStack, cmd);
    return out;
}