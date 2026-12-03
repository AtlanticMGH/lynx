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


int createConfig();
int getPromptConfig(char *out, size_t out_size);
char *expandPrompt(const char *tmpl);
char *getUserName();
char *getDistributionName();
char *getCurrDir();

#endif
