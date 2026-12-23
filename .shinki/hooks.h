#pragma once
#include <cstdio>
#include <string>
FILE* core_file(const char*,const char*,bool=false);
std::string core_path(const char*);
void core_present();
void core_wait(int);
void core_cursor(int,int);
void core_input(int&,int&,int&);
unsigned core_mouse();
const unsigned char* core_keys();
void core_mix(unsigned char*,int);
const char* core_match(unsigned,unsigned,int*);
