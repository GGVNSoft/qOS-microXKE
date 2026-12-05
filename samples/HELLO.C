static void wr(const char*s){ long n=0; while(s[n]) n++; __asm__ volatile("int $0x80"::"a"(1),"D"(s),"S"(n):"memory"); }
void _start(void){
    wr("hello from ELF!\n");
    wr("simple ELF64 loader, any extension\n");
    __asm__ volatile("int $0x80"::"a"(0x3C),"D"(0));
}
