/**
 * A really simple app for testing Leaf.
 * 
 * Build:
 *     clang -g -Wall -Wpedantic -o leafrun32.bin -m32 leafrun.c
 *     clang -g -Wall -Wpedantic -o leafrun64.bin leafrun.c
 * 
 * ****************************************************************************
 * 
 * This file is part of Leaf. Copyright (C) 2024 - 2026 Knot126.
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the “Software”), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 * 
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 * 
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
#include "../leaf_elf.h"
#endif

#define LEAF_IMPLEMENTATION
#include "../leaf.h"

void print_usage(const char *name) {
	fprintf(stderr, "leafrun -- Load and run a function from a shared object using Leaf\n\nUsage:\n%s <function> <object> [ARGS ...]\n\nWhere:\n\t<function> is the symbol name of the function to execute\n\t<object> is the path to the library or executable\n\tARGS are main()-like arguments passed to the function\n", name);
	exit(127);
}

void *my_malloc(size_t size) {
	printf("My secret malloc(%zu) hook!\n", size);
	return malloc(size);
}

typedef int (*Main)(int argc, const char *argv[]) SYSV_ABI;

int main(int argc, const char *argv[]) {
	if (argc < 3) {
		print_usage(argv[0]);
	}
	
	LeafParams params = {
		.pre_extra_size = 0x147,
	};
	
	Leaf *leaf = LeafInit(&params);
	
	if (!leaf) {
		fprintf(stderr, "Leaf init has failed\n");
		return 1;
	}
	
	const char *msg = LeafLoadFromFile(leaf, argv[2]);
	
	if (msg) {
		fprintf(stderr, "Leaf load error: %s\n", msg);
		return 2;
	}
	
	void *orig_malloc = LeafHookPLT(leaf, "malloc", (void *) my_malloc);
	
	if (!orig_malloc) {
		fprintf(stderr, "Failed to PLT hook malloc!\n");
	}
	
	Main m = (Main) LeafSymbolAddr(leaf, argv[1]);
	
	// LeafAddrInfo info;
	// LeafGetAddrInfo(leaf, &info, ((void *)m - 10));
	// fprintf(stderr, "Addr info for <%p>: %s+0x%zx\n", m, info.name, info.offset);
	
	if (!m) {
		m = (Main) LeafGetEntryPoint(leaf);
		
		if (!m) {
			fprintf(stderr, "Symbol not found: %s\n", argv[1]);
			return 3;
		}
		else {
			fprintf(stderr, "Symbol %s not found, use entry point instead\n", argv[1]);
		}
	}
	
	int ret = m(argc - 2, argv + 2);
	
	fprintf(stderr, "Main function returned %d\n", ret);
	
	LeafFree(leaf);
	
	return ret;
}
