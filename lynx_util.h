#ifndef SH_UTIL_H
#define SH_UTIL_H

#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdbool.h>
#include <stdlib.h>
#include <pwd.h>
#include <ctype.h>
#include <sys/stat.h>
#include <errno.h>
#include <termios.h>

typedef struct {
    char command[1024];
} stackEntry;

typedef struct {
    stackEntry *commands;
    //next free entry
    int top;
    //current allocated size
    int capacity;
} Stack;

int createConfig();
int getPromptConfig(char *out, size_t out_size);
char *expandPrompt(const char *tmpl);
char *getUserName();
char *getDistributionName();
char *getCurrDir();

Stack *createStack(int initCapacity);
void destroyStack(Stack *s);
int isStackEmpty(const Stack *s);
int pushStack(Stack *s, const char *cmd);
int popStack(Stack *s, char *out);

#endif
