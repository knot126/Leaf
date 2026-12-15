// clang -o hello32.bin -rdynamic -m32 ./hello_world.c

#include <stdio.h>
#include <string.h>

volatile int *magical_foo;

int foo_world(int argc, const char *argv[]) {
	char namebuf[16];
	
	strcpy((char *) namebuf, argv[1]);
	printf("Magical foo says %u is the magic codepoint!", (unsigned) namebuf[*magical_foo]);
	
	return 0;
}

int main(int argc, const char *argv[]) {
	printf("Normal binary\n");
	
	return 0;
}
