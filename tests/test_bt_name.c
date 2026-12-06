#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../src/bt_name.h"
int main(void)
{
 char out[26],name[16];
 assert(bt_name_valid("RFS MUDGEE-1"));assert(bt_name_valid("My_UV32.1"));
 assert(bt_name_valid("123456789012345"));assert(!bt_name_valid("1234567890123456"));
 assert(!bt_name_valid(""));assert(!bt_name_valid("   "));assert(!bt_name_valid("X\r\nAT+RESET"));
 bt_name_command(out,"TEST",0);assert(!strcmp(out,"AT+NAME=TEST\r\n"));
 bt_name_command(out,"TEST",1);assert(!strcmp(out,"AT+NAMETEST\r\n"));
 bt_name_command(out,"TEST",2);assert(!strcmp(out,"AT+NAMETEST"));
 bt_name_command(out,"123456789012345",0);assert(strlen(out)==25);
 assert(bt_name_parse("+NAME=walkie-talkie|OK|",name)==13&&!strcmp(name,"walkie-talkie"));
 assert(bt_name_parse("NAME:UV32|",name)==4&&!strcmp(name,"UV32"));
 assert(bt_name_parse("OK+Get:UV32",name)==4&&!strcmp(name,"UV32"));
 assert(!bt_name_parse("OK|",name)&&!name[0]);
 assert(!bt_name_parse("NAME=1234567890123456|",name)&&!name[0]);
 const char *shorts[]={"N","NA","NAM","NAME","G","Ge","Get",""};
 for(unsigned i=0;i<sizeof shorts/sizeof shorts[0];i++)assert(!bt_name_parse(shorts[i],name));
 puts("Bluetooth name: validation, command bounds, response parsing and malformed input pass");
}
