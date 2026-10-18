#ifndef DIAG_H
#define DIAG_H

/* Сообщение о неудаче системного вызова. Контракт системных вызовов:
 * при ошибке возвращается -1, а код причины кладётся в errno */
void diag_errno(const char *command, const char *object);

/* Сообщение о неверных аргументах командной строки */
void diag_usage(const char *command, const char *usage);

#endif /* DIAG_H */
