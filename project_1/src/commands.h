#ifndef COMMANDS_H
#define COMMANDS_H

/*
 * Обработчики команд складываются в массив структур с указателями на
 * функции.
 */
typedef int (*command_handler_t)(int argc, char **argv);

struct command {
    const char *name;
    command_handler_t handler;
    const char *usage;
};

/* Поиск команды по имени; возвращает NULL, если команды нет. */
const struct command *command_lookup(const char *name);

int cmd_echo(int argc, char **argv);
int cmd_cat(int argc, char **argv);
int cmd_cp(int argc, char **argv);

int cmd_cd(int argc, char **argv);
int cmd_ls(int argc, char **argv);
int cmd_mkdir(int argc, char **argv);
int cmd_rm(int argc, char **argv);
int cmd_stat(int argc, char **argv);

int cmd_help(int argc, char **argv);
int cmd_exit(int argc, char **argv);

#endif /* COMMANDS_H */
