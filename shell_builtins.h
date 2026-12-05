#ifndef SH_BUILTINS_H
#define SH_BUILTINS_H

#include "lynx_util.h"

int set_prompt(char *arg);
char *get_prompt();

int sh_cd(char **args);
int sh_help(char **args);
int sh_exit(char **args);
int sh_chprmt(char **args);

int sh_num_builtins(void);

char *getHomePath();
int writePrompt(char *newPrompt);
void updatePrompt();

char *commandBack(Stack *backwardsStack, Stack *forwardsStack, char *cmd);
char *commandForward(Stack *backwardsStack, Stack *forwardsStack, char *cmd);

extern char *builtin_str[];
extern int (*builtin_func[])(char**);

#endif
