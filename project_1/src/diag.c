#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "diag.h"

void diag_errno(const char *command, const char *object)
{
    fprintf(stderr, "minibox: %s: %s: %s\n", command, object, strerror(errno));
}

void diag_usage(const char *command, const char *usage)
{
    fprintf(stderr, "minibox: использование: %s %s\n", command, usage);
}
