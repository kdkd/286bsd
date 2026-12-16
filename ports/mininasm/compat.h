#include <fcntl.h>
#include <unistd.h>
#define creat(path, mode) open(path, O_WRONLY | O_CREAT | O_TRUNC, mode)
#define remove(path) unlink(path)
