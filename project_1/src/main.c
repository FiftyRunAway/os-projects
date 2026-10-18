/*
 * Интерпретатор читает со стандартного ввода строки команд и выполняет
 * их через таблицу-диспетчер (commands.c). Поддержка вложенных
 * конструкций shell (for, if, ...) по ТЗ не требуется.
 */

#include <stdio.h>
#include <string.h>

#include "commands.h"

#define LINE_BUF_SIZE 4096
#define MAX_TOKENS 512

static int tokenize(char *line, char **argv, int argv_cap)
{
    int argc = 0;
    char *p = line;

    while (*p != '\0') {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        if (argc >= argv_cap - 1) {
            return -1;
        }
        argv[argc++] = p;

        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
            ++p;
        }
        if (*p != '\0') {
            *p = '\0';
            ++p;
        }
    }
    argv[argc] = NULL;
    return argc;
}

int main(void)
{
    char line[LINE_BUF_SIZE];
    char *argv[MAX_TOKENS];

    /* Читаем команды построчно, пока stdin не исчерпается */
    while (fgets(line, sizeof(line), stdin) != NULL) {
        size_t len = strlen(line);

        if (len > 0 && line[len - 1] != '\n') {
            int ch;
            while ((ch = fgetc(stdin)) != EOF && ch != '\n') {
                /* сброс остатка длинной строки */
            }
            fprintf(stderr, "minibox: строка длиннее %d байт, команда отброшена\n",
                    LINE_BUF_SIZE);
            continue;
        }

        int argc = tokenize(line, argv, MAX_TOKENS);
        if (argc < 0) {
            fprintf(stderr, "minibox: слишком много аргументов в строке\n");
            continue;
        }
        if (argc == 0) {
            continue;
        }

        const struct command *cmd = command_lookup(argv[0]);
        if (cmd == NULL) {
            fprintf(stderr, "minibox: %s: команда не найдена\n", argv[0]);
            continue;
        }

        /* Диспетчеризация */
        cmd->handler(argc, argv);

        /* Сбрасываем буфер stdout после каждой команды */
        fflush(stdout);
    }
    return 0;
}
