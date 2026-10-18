#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "commands.h"
#include "diag.h"

static const struct command commands[] = {
    { "echo",  cmd_echo,  "ARG..." },
    { "cat",   cmd_cat,   "FILE..." },
    { "cp",    cmd_cp,    "SOURCE DESTINATION" },
    { "cd",    cmd_cd,    "PATH" },
    { "ls",    cmd_ls,    "[PATH]" },
    { "mkdir", cmd_mkdir, "PATH" },
    { "rm",    cmd_rm,    "[-r] PATH" },
    { "stat",  cmd_stat,  "PATH" },
    { "help",  cmd_help,  "" },
    { "exit",  cmd_exit,  "[STATUS]" },
};

#define COMMANDS_COUNT (sizeof(commands) / sizeof(commands[0]))

const struct command *command_lookup(const char *name)
{
    for (size_t i = 0; i < COMMANDS_COUNT; ++i) {
        if (strcmp(commands[i].name, name) == 0) {
            return &commands[i];
        }
    }
    return NULL;
}

int cmd_help(int argc, char **argv)
{
    (void)argc; /* аргументы не нужны */
    (void)argv;

    for (size_t i = 0; i < COMMANDS_COUNT; ++i) {
        if (commands[i].usage[0] != '\0') {
            printf("%s %s\n", commands[i].name, commands[i].usage);
        } else {
            printf("%s\n", commands[i].name);
        }
    }
    return 0;
}

/*
 * exit [STATUS] - завершает интерпретатор с кодом возврата STATUS.
 * Используем exit() из <stdlib.h> для сброса буфера stdio
 */
int cmd_exit(int argc, char **argv)
{
    int status = 0;

    if (argc > 2) {
        diag_usage(argv[0], "[STATUS]");
        return 1;
    }
    if (argc == 2) {
        char *end = NULL;
        long value = strtol(argv[1], &end, 10);
        /* Проверяем, что аргумент - целое число без лишнего хвоста:
         * возвращаемые значения функций разбора всегда проверяем. */
        if (end == argv[1] || *end != '\0') {
            fprintf(stderr, "minibox: exit: %s: ожидалось число\n", argv[1]);
            status = 1;
        } else {
            status = (int)value;
        }
    }
    exit(status);
}
