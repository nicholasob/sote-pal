/* guess: the locked cartridge read forms a separate unit. */
extern void func_800CB160(void);
extern void func_800CB1A4(void);

int func_800C99E0(unsigned int address, unsigned int *data);

int func_800C1C80(unsigned int address, unsigned int *data)
{
    register int result;

    func_800CB160();
    result = func_800C99E0(address, data);
    func_800CB1A4();
    return result;
}
