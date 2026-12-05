#include "lynx_util.h"
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

char *getCurrDir(){
    char *cwd = getcwd(NULL, 0);
    char *lastToken;
    char *savedToken;

    if (cwd != NULL) {
        char* token = strtok(cwd, "/");
        while (token != NULL) {
            lastToken = token;
            token = strtok(NULL, "/");
        }
        if(lastToken != NULL){
            savedToken = malloc(strlen(lastToken)+1);
            if(savedToken != NULL)
                strcpy(savedToken, lastToken);
        }
        free(cwd); // Must be freed!
        return savedToken;

    } else {
        fprintf(stderr, "sh: get directory error\n");
        exit(EXIT_FAILURE);
    }
}

char *getHomePath(){
    char *home = getenv("HOME");
    if(!home){
        //fallback, get userid, look up user id, look up user home dir
        struct passwd *pw = getpwuid(geteuid());
        if(!pw) return NULL;
        home = pw->pw_dir;
    }
    return home;
}

int getPromptConfig(char *out, size_t out_size){
    char path[256];

    char *home = getHomePath();
    if(home == NULL) return -1;
    snprintf(path, sizeof path, "%s/.config/lynx/config", home);

    FILE *f = fopen(path, "r");

    if(!f){
        // file doesnt exist: create and reopen
        if(createConfig() != 0)
            return -1;
        f = fopen(path, "r");
        if(!f)
            return -1;
    }

    // key to search for
    const char *key = "prompt=";
    size_t key_len = strlen(key);

    // line buffer and return value
    char line[256];
    int ret = -1;

    // read file line by line
    while (fgets(line, sizeof line, f)) {
        // skip lines without the key
        if (strncmp(line, key, key_len) != 0)
            continue;

        // value starts after the key
        char *val = line + key_len;

        // remove newline
        val[strcspn(val, "\r\n")] = '\0';

        // remove surrounding quotes
        size_t len = strlen(val);
        if (len >= 2 && val[0] == '"' && val[len - 1] == '"') {
            val[len - 1] = '\0';
            val++;
        }

        // copy value into caller's buffer
        snprintf(out, out_size, "%s", val);
        ret = 0;
        break;
    }

    // close file
    fclose(f);
    return ret;
}

char *expandPrompt(const char *tmpl){
    size_t cap = 64;
    size_t pos = 0;
    char *out = malloc(cap);
    if(!out){
        fprintf(stderr, "sh: allocation error\n");
        exit(EXIT_FAILURE);
    }

    for(const char *p = tmpl; *p; p++){
        const char *repl = NULL;
        // small buffer so every result is a string: max 2 chars ('\' + char) + '\0' = 3 bytes
        char single[3];

        //is char not '\'? then use it as is
        if(*p != '\\'){
            // copy char into single, so strlen/memcpy below only see this one char
            // p would point to the whole rest of the template
            single[0] = *p;
            single[1] = '\0';
            repl = single;
        } else {
            //backslash found: move to next char
            p++;
            //is char null character: break
            if(*p == '\0') break;

            // check if char is one of cases, if so replace accordingly
            // otherwise: keep it unchanged
            switch(*p){
                case 'u': repl = getUserName();         break;
                case 'd': repl = getDistributionName(); break;
                case 'w': repl = getCurrDir();          break;
                case '\\': repl = "\\";                 break;

                default:
                    // keeping it unchanged
                    // write backslash (already consumed by p++)
                    // write char
                    single[0] = '\\';
                    single[1] = *p;
                    single[2] = '\0';
                    repl = single;
            }
        }

        size_t len = strlen(repl);

        // grow buffer until replacement + '\0' fit
        // +1 keeps room for the final '\0', while: one doubling may not be enough
        while(pos + len + 1 > cap){
            cap *= 2;
            // use tmp, so out is not lost if realloc fails
            char *tmp = realloc(out, cap);
            if(!tmp){
                fprintf(stderr, "sh: allocation error\n");
                free(out);
                exit(EXIT_FAILURE);
            }
            out = tmp;
        }

        //copy replacement into out
        memcpy(out + pos, repl, len);
        pos += len;
    }
    //terminate the finished string
    out[pos] = '\0';
    return out;
}

//creates config file if file not found
int createConfig(){
    char dir[256];
    char path[256];
    char *home = getHomePath();
    if(home == NULL) return -1;

    // ~/.config
    if(snprintf(dir, sizeof dir, "%s/.config", home) >= (int)sizeof dir)
        return -1;
    if(mkdir(dir, 0755) == -1 && errno != EEXIST){
        perror("sh");
        return -1;
    }

    // ~/.config/lynx
    if(snprintf(dir, sizeof dir, "%s/.config/lynx", home) >= (int)sizeof dir)
        return -1;
    if(mkdir(dir, 0755) == -1 && errno != EEXIST){
        perror("sh");
        return -1;
    }

    // ~/.config/lynx/config
    if(snprintf(path, sizeof path, "%s/.config/lynx/config", home) >= (int)sizeof path)
        return -1;

    FILE *f = fopen(path, "w");
    if(!f){
        perror("sh");
        return -1;
    }

    fputs("# \\u : username\n"
            "# \\d : distribution name if found otherwise linux\n"
            "prompt=\"[\\u@\\d]$ \"\n", f);

    fclose(f);
    return 0;
}

char *getUserName(){
  uid_t uid = geteuid();
  struct passwd *pw = getpwuid(uid);
  if (pw)
  {
    return pw->pw_name;
  }
  return "";
}



// reads DISTRIB_ID from /etc/lsb-release into out; 0 = success, -1 = error
int get_distrib_id(char *out, size_t out_size){
    // open file
    FILE *f = fopen("/etc/lsb-release", "r");
    if (!f)
        return -1;

    // key to search for
    const char *key = "DISTRIB_ID=";
    size_t key_len = strlen(key);

    // line buffer and return value
    char line[256];
    int ret = -1;

    // read file line by line
    while (fgets(line, sizeof line, f)) {
        // skip lines without the key
        if (strncmp(line, key, key_len) != 0)
            continue;

        // value starts after the key
        char *val = line + key_len;

        // remove newline
        val[strcspn(val, "\r\n")] = '\0';

        // remove surrounding quotes
        size_t len = strlen(val);
        if (len >= 2 && val[0] == '"' && val[len - 1] == '"') {
            val[len - 1] = '\0';
            val++;
        }

        // copy value into caller's buffer
        snprintf(out, out_size, "%s", val);
        ret = 0;
        break;
    }

    // close file
    fclose(f);
    return ret;
}

char *getDistributionName(){
    static char id[64];
    if (get_distrib_id(id, sizeof id) == 0){
        for(int i = 0; id[i]; i++){
          id[i] = tolower(id[i]);
        }
        return id;
    }
    else
        return "linux";
}


//stack used for command scrolling

Stack *createStack(int initCapacity){
    Stack *s = malloc(sizeof(Stack)*initCapacity);
    if(!s) return NULL;
    //allocate commands array
    s->commands = malloc(sizeof(stackEntry) * initCapacity);
    //fallback
    if (!s->commands) {
        free(s);
        return NULL;
    }
    s->top = 0;
    s->capacity = initCapacity;
    return s;
}

void destroyStack(Stack *s){
    if(!s) return;
    free(s->commands);
    free(s);
}

int isStackEmpty(const Stack *s){
    return s->top == 0;
}

int pushStack(Stack *s, const char *cmd){
    //stack full? realloc with twice the size
    if(s->top == s->capacity){
        int newCap = s->capacity * 2;
        stackEntry *tmp = realloc(s->commands, sizeof(stackEntry)*newCap);
        if(!tmp) return -1;
        s->commands = tmp;
        s->capacity = newCap;
    }
    //copy command to top position of stack
    strncpy(s->commands[s->top].command, cmd, 1024-1);
    //append \0 as last byte
    s->commands[s->top].command[1024-1] = '\0';
    s->top++;
    return 0;
}

int popStack(Stack *s, char *out){
    if (isStackEmpty(s)) return -1;
    s->top--;
    strcpy(out, s->commands[s->top].command);
    return 0;
}

//disable canonical mode
static struct termios orig_termios;

void disableRawMode(){
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enableRawMode(){
    if(tcgetattr(STDIN_FILENO, &orig_termios) == -1){
        perror("tcgetattr");
        exit(1);
    }
    atexit(disableRawMode);

    struct termios raw = orig_termios;
    //disable conanical mode and echo
    raw.c_lflag &= ~(ICANON | ECHO);
    //read() waits for at least 1 char
    raw.c_cc[VMIN] = 1;
    //no timeout
    raw.c_cc[VTIME] = 0;

    if(tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1){
        perror("tcgetattr");
        exit(1);
    }
}

