int puts(char *text);

struct station {
    int reading;
    char count;
};

static struct station sample;
static int offset = 14;

int main(int argc, char **argv)
{
    struct station local;

    local.reading = 20;
    local.count = 7;
    local.count++;
    sample.reading = local.reading + offset + local.count;
    switch (sample.reading) {
    case 42:
        puts("SubC compiled this structure on 286BSD");
        return argc == 1 && argv[1] == (char *)0 ? sample.reading : 1;
    default:
        return 2;
    }
}
