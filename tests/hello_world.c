// clang -o hello32.bin -rdynamic -m32 ./hello_world.c

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

volatile char * volatile foo;

int print_with_name(const char *name) {
	strcpy(foo, "It's magic, joel, it's magic!");
	
	if (!strcmp(name, "test")) {
		printf("Just testing? Hello!\n");
		return 1;
	}
	else if (strlen(name) > 30) {
		printf("Woah, you have a reallly long name! I don't think I can say it.\n");
		return 2;
	}
	else {
		printf("Hello, %s!\n", name);
		return 0;
	}
}

int main(int argc, const char *argv[]) {
	if (argc < 2) {
		printf("Hello, world!\n");
	}
	else {
		foo = malloc(169);
		print_with_name(argv[1]);
		printf("%s\n", foo);
	}
	
	return 0;
}
