/* A callback address needs an indexed local .text target. */
typedef void *(*Handler)(void *, short *, int, int, void *);
typedef int (*SetParam)(void *, int, void *);
typedef struct {
    void *source;
    Handler handler;
    SetParam setParam;
    short input, output;
    int type;
    void *destination;
    int first;
} Save;

extern void func_800CCEA0(void *filter, Handler handler, SetParam set, int type);
extern void *func_800C7B34(void *, short *, int, int, void *);

static int func_800C7B00(void *filter, int command, void *value)
{
    Save *save = filter;

    switch (command) {
        case 1:
            save->source = value;
            break;
        case 6:
            save->destination = value;
            break;
        default:
            break;
    }
    return 0;
}

void func_800C55D0(Save *save)
{
    func_800CCEA0(save, func_800C7B34, func_800C7B00, 3);
    save->destination = 0;
    save->first = 1;
}
