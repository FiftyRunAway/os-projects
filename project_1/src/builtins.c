/*
 * Реализации команд minibox.
 *
 * Файлы открываются и читаются системными вызовами open/read/close
 *
 * Каталоги просматриваются через opendir/readdir/closedir,
 * атрибуты файлов - через stat/lstat
 *
 * Контракт системных вызовов: успех - 0 или число
 * обработанных байт, ошибка - -1, причина - в errno. Ошибки печатаются
 * в stderr через diag_errno, код возврата команды - ненулевой.
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "commands.h"
#include "diag.h"

/* Крупный буфер копирования уменьшает число системных вызовов */
#define COPY_BUF_SIZE (64 * 1024)

/*
 * echo ARG... - выводит аргументы через пробел и перевод строки в stdout.
 */
int cmd_echo(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (i > 1) {
            putchar(' ');
        }
        fputs(argv[i], stdout);
    }
    putchar('\n');
    return 0;
}

/*
 * cat_one - выводит содержимое одного файла в stdout.
 * Возвращает 0 при успехе, 1 при ошибке.
 */
static int cat_one(const char *path)
{
    char buf[COPY_BUF_SIZE];

    /* open(O_RDONLY) - то же, что fopen(path, "r"), но на уровне syscall */
    int fd = open(path, O_RDONLY);
    if (fd == -1) {
        diag_errno("cat", path);
        return 1;
    }

    for (;;) {
        /* read может вернуть меньше запрошенного даже не в конце файла: поэтому не "один read = всё содержимое" */
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n == -1) {
            diag_errno("cat", path);
            close(fd);
            return 1;
        }
        if (n == 0) {
            break; /* конец файла */
        }
        /* fwrite сам разбивает данные на порции и возвращает число записанных байт; */
        if (fwrite(buf, 1, (size_t)n, stdout) != (size_t)n) {
            diag_errno("cat", "<stdout>");
            close(fd);
            return 1;
        }
    }

    /* закрываем дескриптор, как только файл больше не нужен */
    if (close(fd) == -1) {
        diag_errno("cat", path);
        return 1;
    }
    return 0;
}

/* cat FILE... - выводит содержимое перечисленных файлов подряд */
int cmd_cat(int argc, char **argv)
{
    if (argc < 2) {
        diag_usage("cat", "FILE...");
        return 1;
    }

    int status = 0;
    for (int i = 1; i < argc; ++i) {
        status |= cat_one(argv[i]);
    }
    return status;
}

/*
 * cp_file - копирует содержимое файла source в destination.
 *
 * Схема:
 *   open(O_RDONLY) -> open(O_WRONLY | O_CREAT | O_TRUNC, 0644)
 *   -> цикл read/write с обработкой частичных передач -> close.
 */
static int cp_file(const char *source, const char *destination)
{
    char buf[COPY_BUF_SIZE];
    int status = 1;

    int in_fd = open(source, O_RDONLY);
    if (in_fd == -1) {
        diag_errno("cp", source);
        return 1;
    }

    /* O_TRUNC усекает существующий файл до нуля, O_CREAT создаёт файл */
    int out_fd = open(destination, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd == -1) {
        diag_errno("cp", destination);
        close(in_fd);
        return 1;
    }

    for (;;) {
        ssize_t n = read(in_fd, buf, sizeof(buf));
        if (n == -1) {
            diag_errno("cp", source);
            goto fail;
        }
        if (n == 0) {
            break; /* конец входного файла */
        }

        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w == -1) {
                diag_errno("cp", destination);
                goto fail;
            }
            off += w;
        }
    }

    status = 0; /* всё содержимое скопировано */

fail:
    /* goto fail для освобождения ресурсов на всех путях выхода */
    if (close(in_fd) == -1 && status == 0) {
        diag_errno("cp", source);
        status = 1;
    }
    if (close(out_fd) == -1 && status == 0) {
        diag_errno("cp", destination);
        status = 1;
    }
    return status;
}

/* cp SOURCE DESTINATION - копирует содержимое файла в новый файл. */
int cmd_cp(int argc, char **argv)
{
    if (argc != 3) {
        diag_usage("cp", "SOURCE DESTINATION");
        return 1;
    }
    return cp_file(argv[1], argv[2]);
}

/*
 * cd PATH - меняет текущий каталог процесса.
 *
 * Текущий каталог - это атрибут процесса: после chdir все относительные пути
 * во всех следующих командах интерпретатора считаются от нового каталога.
 */
int cmd_cd(int argc, char **argv)
{
    if (argc != 2) {
        diag_usage("cd", "PATH");
        return 1;
    }
    if (chdir(argv[1]) == -1) {
        diag_errno("cd", argv[1]);
        return 1;
    }
    return 0;
}

/* Компаратор для qsort */
static int cmp_name(const void *a, const void *b)
{
    const char *const *na = a;
    const char *const *nb = b;
    return strcmp(*na, *nb);
}

/*
 * ls_one - печатает содержимое каталога path в алфавитном порядке
 *
 * Имена сначала собираются в память одним проходом
 * opendir/readdir/closedir, затем сортируются
 */
static int ls_one(const char *path)
{
    DIR *dir = opendir(path);
    if (dir == NULL) {
        diag_errno("ls", path);
        return 1;
    }

    /* Динамический массив имён: массив растёт удвоением через realloc */
    char **names = NULL;
    size_t count = 0;
    size_t capacity = 0;
    int status = 0;

    errno = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (count == capacity) {
            size_t new_capacity = (capacity == 0) ? 16 : capacity * 2;
            char **tmp = realloc(names, new_capacity * sizeof(*tmp));
            if (tmp == NULL) {
                fprintf(stderr, "minibox: ls: %s: нехватка памяти\n", path);
                status = 1;
                break;
            }
            names = tmp;
            capacity = new_capacity;
        }
        /* d_name живёт во внутренней структуре DIR: следующая readdir
         * перезапишет её, поэтому имя нужно скопировать */
        names[count] = strdup(entry->d_name);
        if (names[count] == NULL) {
            fprintf(stderr, "minibox: ls: %s: нехватка памяти\n", path);
            status = 1;
            break;
        }
        ++count;
        errno = 0;
    }
    if (errno != 0) {
        diag_errno("ls", path);
        status = 1;
    }
    closedir(dir);

    qsort(names, count, sizeof(names[0]), cmp_name);
    for (size_t i = 0; i < count; ++i) {
        printf("%s\n", names[i]);
    }

    for (size_t i = 0; i < count; ++i) {
        free(names[i]);
    }
    free(names);
    return status;
}

/* ls [PATH] - список файлов каталога */
int cmd_ls(int argc, char **argv)
{
    if (argc > 2) {
        diag_usage("ls", "[PATH]");
        return 1;
    }
    const char *path = (argc == 2) ? argv[1] : ".";

    /* не lstat */
    struct stat st;
    if (stat(path, &st) == -1) {
        diag_errno("ls", path);
        return 1;
    }

    /* Не каталог - печатаем сам путь */
    if (!S_ISDIR(st.st_mode)) {
        printf("%s\n", path);
        return 0;
    }
    return ls_one(path);
}

/*
 * mkdir PATH - создаёт каталог
 */
int cmd_mkdir(int argc, char **argv)
{
    if (argc != 2) {
        diag_usage("mkdir", "PATH");
        return 1;
    }
    if (mkdir(argv[1], 0777) == -1) {
        diag_errno("mkdir", argv[1]);
        return 1;
    }
    return 0;
}


static int rm_path(const char *path, int recursive);

/*
 * rm_dir_recursive - рекурсивно удаляет содержимое каталога и сам каталог
 */
static int rm_dir_recursive(const char *dirpath)
{
    DIR *dir = opendir(dirpath);
    if (dir == NULL) {
        diag_errno("rm", dirpath);
        return 1;
    }

    int status = 0;

    errno = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        /* "." и ".." - жесткие ссылки на сам каталог и на родителя
         * их удалять нельзя, иначе обход не завершится */
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        /* если строка не поместилась целиком, путь обрезан и работать с ним нельзя */
        char child[PATH_MAX];
        int printed = snprintf(child, sizeof(child), "%s/%s", dirpath, entry->d_name);
        if (printed < 0 || (size_t)printed >= sizeof(child)) {
            fprintf(stderr, "minibox: rm: %s/%s: путь слишком длинный\n",
                    dirpath, entry->d_name);
            status = 1;
            continue;
        }
        status |= rm_path(child, 1);
        errno = 0;
    }
    if (errno != 0) {
        diag_errno("rm", dirpath);
        status = 1;
    }
    closedir(dir);

    /* Каталог удаляется только когда пуст: rmdir */
    if (rmdir(dirpath) == -1) {
        diag_errno("rm", dirpath);
        status = 1;
    }
    return status;
}

/*
 * rm_path - удаляет один элемент файловой системы
 *
 * Тип элемента определяется lstat, а не stat: поэтому симлинк
 * удаляется как ссылка, а не как объект, на который он указывает
 */
static int rm_path(const char *path, int recursive)
{
    struct stat st;
    if (lstat(path, &st) == -1) {
        diag_errno("rm", path);
        return 1;
    }

    if (!S_ISDIR(st.st_mode)) {
        /* unlink удаляет запись каталога; inode и данные
         * освобождаются, когда число жестких ссылок становится 0
         * и файл никем не открыт */
        if (unlink(path) == -1) {
            diag_errno("rm", path);
            return 1;
        }
        return 0;
    }

    if (!recursive) {
        fprintf(stderr, "minibox: rm: %s: это каталог, требуется -r\n", path);
        return 1;
    }
    return rm_dir_recursive(path);
}

/* rm [-r] PATH - удалить файл, либо каталог рекурсивно при флаге -r */
int cmd_rm(int argc, char **argv)
{
    int recursive = 0;
    const char *path = NULL;

    if (argc == 2 && strcmp(argv[1], "-r") != 0) {
        path = argv[1];
    } else if (argc == 3 && strcmp(argv[1], "-r") == 0) {
        recursive = 1;
        path = argv[2];
    } else {
        diag_usage("rm", "[-r] PATH");
        return 1;
    }
    return rm_path(path, recursive);
}

/*
 * Тип выделяется маской S_IFMT: старшие биты st_mode кодируют тип
 * файла, младшие 9 бит - права rwxrwxrwx.
 */
static const char *file_type_str(mode_t mode)
{
    switch (mode & S_IFMT) {
    case S_IFREG:  return "regular file";
    case S_IFDIR:  return "directory";
    case S_IFLNK:  return "symbolic link";
    case S_IFCHR:  return "character device";
    case S_IFBLK:  return "block device";
    case S_IFIFO:  return "FIFO";
    case S_IFSOCK: return "socket";
    default:       return "unknown";
    }
}

/*
 * perm_string - рендерит права в форме "rwxrwxrwx: раскладка st_mode - FFFFsstrwxrwxrwx,
 * биты s/S/t/T "занимают место" бита x своей категории.
 */
static void perm_string(mode_t mode, char out[10])
{
    out[0] = (mode & S_IRUSR) ? 'r' : '-';
    out[1] = (mode & S_IWUSR) ? 'w' : '-';
    out[2] = (mode & S_IXUSR) ? ((mode & S_ISUID) ? 's' : 'x')
                              : ((mode & S_ISUID) ? 'S' : '-');
    out[3] = (mode & S_IRGRP) ? 'r' : '-';
    out[4] = (mode & S_IWGRP) ? 'w' : '-';
    out[5] = (mode & S_IXGRP) ? ((mode & S_ISGID) ? 's' : 'x')
                              : ((mode & S_ISGID) ? 'S' : '-');
    out[6] = (mode & S_IROTH) ? 'r' : '-';
    out[7] = (mode & S_IWOTH) ? 'w' : '-';
    out[8] = (mode & S_IXOTH) ? ((mode & S_ISVTX) ? 't' : 'x')
                              : ((mode & S_ISVTX) ? 'T' : '-');
    out[9] = '\0';
}

/*
 * stat PATH - информация о файле: размер, тип, число жестких ссылок
 * и права доступа в восьмеричном виде, inode и владелец
 */
int cmd_stat(int argc, char **argv)
{
    if (argc != 2) {
        diag_usage("stat", "PATH");
        return 1;
    }
    const char *path = argv[1];

    /* lstat: символическая ссылка должна показаться как символическая ссылка */
    struct stat st;
    if (lstat(path, &st) == -1) {
        diag_errno("stat", path);
        return 1;
    }

    char perms[10];
    perm_string(st.st_mode, perms);

    printf("  File: %s\n", path);
    printf("  Size: %lld\tType: %s\n",
           (long long)st.st_size, file_type_str(st.st_mode));
    printf("Access: (%04o/%s)  Uid: (%u)  Gid: (%u)\n",
           (unsigned)(st.st_mode & 07777), perms,
           (unsigned)st.st_uid, (unsigned)st.st_gid);
    printf("Inode: %llu   Links: %lu\n",
           (unsigned long long)st.st_ino, (unsigned long)st.st_nlink);

    if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        /* readlink НЕ дописывает '\0' в конец строки - дописываем вручную */
        ssize_t n = readlink(path, target, sizeof(target) - 1);
        if (n == -1) {
            diag_errno("stat", path);
            return 1;
        }
        target[n] = '\0';
        printf("  Link -> %s\n", target);
    }
    return 0;
}
