#ifndef VLITHER_SERVER_ADDRESS_H
#define VLITHER_SERVER_ADDRESS_H
#include <ctype.h>
#include <stddef.h>
#include <string.h>

// Keep saved and connected addresses identical, including older padded inputs.
static inline void server_address_trim(char* address,size_t capacity) {
 if(!address||!capacity)return;
 address[capacity-1]=0;
 size_t begin=0,end=strlen(address);
 while(begin<end&&isspace((unsigned char)address[begin]))begin++;
 while(end>begin&&isspace((unsigned char)address[end-1]))end--;
 memmove(address,address+begin,end-begin);address[end-begin]=0;
}
#endif
