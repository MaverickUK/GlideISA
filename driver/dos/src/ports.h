/* Port access, for DOS and Windows 95/98/Me, where programs may use ports directly. Flat pointers. */
#ifndef PORTS_H
#define PORTS_H
u32  inw_(int port);
#pragma aux inw_ = "xor eax,eax" "in ax,dx" __parm [__edx] __value [__eax]
u32  inb_(int port);
#pragma aux inb_ = "xor eax,eax" "in al,dx" __parm [__edx] __value [__eax]
void outb_(int port, u32 v);
#pragma aux outb_ = "out dx,al" __parm [__edx] [__eax]
void outw_(int port, u32 v);
#pragma aux outw_ = "out dx,ax" __parm [__edx] [__eax]
void outsd_(int port, const void *p, u32 n);
#pragma aux outsd_ = "cld" "rep outsd" __parm [__edx] [__esi] [__ecx] __modify [__esi __ecx]
void insw_(int port, void *p, u32 n);
#pragma aux insw_ = "cld" "rep insw" __parm [__edx] [__edi] [__ecx] __modify [__edi __ecx]   /* ES is flat, as the compiler assumes too */
#endif
