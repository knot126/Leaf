/**
 * Leaf: a single header ELF loader Always loads sections as RWX. Primarily
 * targets Android, GNU/Linux and Windows, supporting AArch32, AArch64, i386
 * and AMD64.
 * 
 * Please note that this isn't a complete ELF loader, though it can load many
 * ELFs.
 * 
 * ****************************************************************************
 * 
 * HOW TO USE
 * 
 * On Linux based OSes, to add Leaf to your project, simpily do
 * 
 *     #define LEAF_IMPLEMENTATION
 *     #include "leaf.h"
 * 
 * in ONE file.
 * 
 * For info on how to use Leaf, see our docs at:
 * 
 *     https://knot126.github.io/docs/leaf/html/reference/elf.html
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

#if !defined(__arm__) && !defined(__aarch64__) && !defined(__i386__) && !defined(__x86_64__)
	#error "This platform isn't supported by Leaf yet!"
#endif

#ifndef LEAF_HEADER
#define LEAF_HEADER

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <stdint.h>
#include <stdarg.h>

#ifndef _WIN32
	#include <dlfcn.h>
	#include <sys/mman.h>
	#include <elf.h>
#else
	#include <memoryapi.h>
	#include <sysinfoapi.h>
	
	#ifdef LEAF_INCLUDE_ELF_HEADER
		#include "leaf_elf.h"
	#endif
#endif

#ifndef LEAF_NO_STDIO
	#include <stdio.h>
#endif

#if defined(__arm__) || defined(__i386__)
	#define LEAF_32BIT
#endif

#ifdef LEAF_32BIT
	#define LEAF_CURRENT_CLASS 1
	#define LeafEhdr   Elf32_Ehdr
	#define LeafPhdr   Elf32_Phdr
	#define LeafDyn    Elf32_Dyn
	#define LeafRel    Elf32_Rel
	#define LeafRela   Elf32_Rela
	#define LeafSym    Elf32_Sym
	#define LeafAddr   Elf32_Addr
	#define LeafAddend Elf32_Sword
	#define LeafRelocSym(i) (i >> 8)
	#define LeafRelocType(i) (i & 0xff)
#else
	#define LEAF_CURRENT_CLASS 2
	#define LeafEhdr   Elf64_Ehdr
	#define LeafPhdr   Elf64_Phdr
	#define LeafDyn    Elf64_Dyn
	#define LeafRel    Elf64_Rel
	#define LeafRela   Elf64_Rela
	#define LeafSym    Elf64_Sym
	#define LeafAddr   Elf64_Addr
	#define LeafAddend Elf64_Sxword
	#define LeafRelocSym(i) (i >> 32)
	#define LeafRelocType(i) (i & 0xffffffff)
#endif

#ifndef LEAF_MAX_ERROR_STRING_SIZE
	#define LEAF_MAX_ERROR_STRING_SIZE 2048
#endif

// TODO: Make our own version of elf.h so we don't have to include stuff like
// this
#ifndef DT_GNU_HASH
	#define DT_GNU_HASH 0x6ffffef5
#endif

#ifndef DF_1_PIE
	#define DF_1_PIE 0x08000000
#endif

#ifndef DT_SYMTABSZ
	#define DT_SYMTABSZ 39
#endif

#ifndef R_X86_64_IRELATIVE
	#define R_X86_64_IRELATIVE 37
#endif

// Same for 32/64 bit
#define LeafSymBind(i) (i >> 4)
#define LeafSymType(i) (i & 0xf)

typedef uint8_t LeafByte;

struct Leaf;

typedef void *(*LeafDlopenFunction)(struct Leaf *self, const char *name);
typedef void *(*LeafDlsymFunction)(struct Leaf *self, void *handle, const char *symbol);
typedef void (*LeafDlcloseFunction)(struct Leaf *self, void *handle);

typedef struct LeafLoadedSegment {
	LeafByte *addr;
	size_t orig_addr;
	size_t size;
	size_t orig_flags;
} LeafLoadedSegment;

typedef enum LeafFlags {
	// Don't call LeafDoInit() in LeafLoad()
	LEAF_DONT_INIT = (1 << 0),
	
	// Ignore errors while trying to load shared libraries that the loaded ELF
	// depends on.
	LEAF_IGNORE_NEEDED_LIB_ERRORS = (1 << 1),
} LeafFlags;

typedef struct LeafParams {
	// Request a fixed load address for ELFs which can be loaded at any address.
	// Set to 0/NULL to disable this feature.
	size_t load_address;
	
	// Leaf can optionally allocate an extra segment before and/or after the
	// main binary, so that hooking libraries can hook small functions by first
	// jumping into a trampoline located in these segments, which then does
	// the actual jump, or so that users can add their own code and patch the
	// binary to jump to it.
	size_t pre_extra_size;
	size_t post_extra_size;
	
	// On and off options used when creating an instance
	LeafFlags flags;
} LeafParams;

typedef struct Leaf {
	// User data - this can be used to provide a user-defined context for
	// callback functions like the custom dlopen, dlsym, and dlclose
	// implementations.
	void *user_data;
	
	// Name of this binary for things like LeafGetAddrInfo() - currently there
	// is no way to set this from the API; however, it is set automatically by
	// LeafLoadFromFile().
	char *label;
	
	// Headers
	LeafEhdr *ehdr;
	LeafPhdr **phdrs;
	
	// Segments of the program
	LeafLoadedSegment *segments;
	size_t segment_count;
	bool fixed;
	
	// For position indepentent objects, Leaf loads all segments into one huge
	// block of memory. TODO: Is this okay behaviour?
	LeafByte *block;
#ifdef _WIN32
	void *block_handle;
#endif
	size_t block_size;
	
	// dlopen() handles for libs required by this ELF
	void **dl_handles;
	size_t dl_handle_count;
	
	// Pointer to string and symbol table in the loaded binary
	const char *strtab;
	size_t strtab_size;
	LeafSym *symtab;
	size_t sym_count;
	
	// Relocations and PLT relocations
	size_t reloc_types;
	
	void *relocs;
	size_t reloc_count;
	size_t reloc_ent_size;
	
	void *plt_relocs;
	size_t plt_reloc_count;
	
	// Init function array (not needed by the loader after loading, but kept for
	// reference)
	void **init_array;
	size_t init_count;
	
	// Finialisation function array
	void **fini_array;
	size_t fini_count;
	
	// Callbacks for loading external libraries
	// On Linux, the defaults use dlopen, dlsym, and dlclose
	// On Windows, the defaults are a no-op implementation
	LeafDlopenFunction dl_open;
	LeafDlsymFunction dl_sym;
	LeafDlcloseFunction dl_close;
	
	// Params used when this instance was created
	LeafParams params;
	
	// Current error message. Please note that if the error message isn't
	// dynamic then Leaf may return a static string instead of using this field.
	char error_message[LEAF_MAX_ERROR_STRING_SIZE];
} Leaf;

/**
 * Structure used for functions that corellate a given program address to a
 * symbol name and offset, similar to dladdr.
 */
typedef struct LeafAddrInfo {
	const char *name;
	size_t offset;
	LeafSym *symbol;
} LeafAddrInfo;

typedef struct LeafStream {
	uint8_t *data;
	size_t size;
	size_t pos;
} LeafStream;

#define LEAF_EXTRA_PRE (-1)
#define LEAF_EXTRA_POST (-2)

Leaf *LeafInit(const LeafParams *params);
const char *LeafLoad(Leaf *self, LeafStream *stream);
const char *LeafLoadFromBuffer(Leaf *self, void *contents, size_t length);
#ifndef LEAF_NO_STDIO
const char *LeafLoadFromFile(Leaf *self, const char *path);
#endif
void LeafDoInit(Leaf *self);
void *LeafGetEntryPoint(Leaf *self);
void *LeafSymbolAddr(Leaf *self, const char *symbol_name);
LeafSym *LeafSymbolInfo(Leaf *self, const char *symbol_name);
bool LeafGetAddrInfo(Leaf *self, LeafAddrInfo *info, const void *address);
void *LeafHookPLT(Leaf *self, const char *symbol, void *hook);
void *LeafGetRealAddr(Leaf *self, size_t virt_addr);
void *LeafGetSegment(Leaf *self, int64_t index, size_t *segment_size);
void LeafFinish(Leaf *self);
void LeafFree(Leaf *self);

#ifdef LEAF_IMPLEMENTATION

/******************************************************************************
 * Welcome to the Leaf codebase! Here are some general documents you should
 * find helpful while hacking on Leaf:
 * 
 * - ELF Spec: https://gabi.xinuos.com/
 *             https://github.com/xinuos/gabi
 * 
 * - System V ABI Base: https://www.sco.com/developers/gabi/latest/contents.html
 * 
 * - AArch32/64 ABI: https://github.com/ARM-software/abi-aa
 * - i386       ABI: http://www.sco.com/developers/devspecs/abi386-4.pdf
 * - AMD64      ABI: https://gitlab.com/x86-psABIs/x86-64-ABI
 * (OS dev wiki has more: https://wiki.osdev.org/System_V_ABI)
 * 
 * Please note that in Leaf we generally care about the loading side of things,
 * so for example sections are not relevant to what we do.
 ******************************************************************************/

typedef enum LeafRelocatorFlags {
	LEAF_RELOC_SYMBOL_ONLY = 1,
} LeafRelocatorFlags;

// Logging stuff dependent on platform
#ifndef LEAF_NO_LOGGING
	#ifdef __ANDROID__
		#include <android/log.h>
		#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "Leaf", __VA_ARGS__)
	#else
		#include <stdio.h>
		#define LOG(...) fprintf(stderr, "[LEAF]" __VA_ARGS__);
	#endif
#else
	#define LOG(...)
#endif

// Windows page size
#ifdef _WIN32
static inline size_t getpagesize(void) {
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	return info.dwPageSize;
}

#define MAP_FAILED NULL
#endif

#if defined(__i386__) || defined(__x86_64__)
#define SYSV_ABI __attribute__((sysv_abi))
#else
#define SYSV_ABI
#endif


const char *LeafSetError(Leaf *self, const char *format, ...) {
	/**
	 * Set the dynamic error message associated with this Leaf instance.
	 */
	
	va_list args;
	va_start(args, format);
	vsnprintf(self->error_message, LEAF_MAX_ERROR_STRING_SIZE, format, args);
	va_end(args);
	return self->error_message;
}

static LeafStream *LeafStreamInit(uint8_t *buffer, size_t size) {
	/**
	 * Makes a read stream around the given buffer
	 */
	
	LeafStream *self = malloc(sizeof *self);
	
	if (!self) {
		return NULL;
	}
	
	memset(self, 0, sizeof *self);
	
	self->data = buffer;
	self->size = size;
	
	return self;
}

static size_t LeafStreamReadInto(LeafStream *self, size_t count, void *buffer) {
	/**
	 * Read data from the stream into the given buffer, returns number of bytes
	 * read.
	 */
	
	if (self->pos + count > self->size) {
		return 0;
	}
	
	memcpy(buffer, self->data + self->pos, count);
	
	self->pos += count;
	
	return count;
}

static void *LeafStreamRead(LeafStream *self, size_t count) {
	/**
	 * Read `count` bytes from the stream into a dynamically allocated buffer.
	 */
	
	if (self->pos + count > self->size) {
		return NULL;
	}
	
	void *data = malloc(count);
	
	if (!data) {
		return NULL;
	}
	
	LeafStreamReadInto(self, count, data);
	
	return data;
}

static void *LeafStreamGetptr(LeafStream *self) {
	return self->data + self->pos;
}

static void LeafStreamSetpos(LeafStream *self, size_t pos) {
	self->pos = pos;
}

static void LeafStreamFree(LeafStream *self) {
	free(self);
}

////////////////////////////////////////////////////////////////////////////////
// Stub functions
/////////////////
static SYSV_ABI int Leaf__cxa_atexit(void (*func)(void *), void *arg, void *dso_handle) {
	return 0;
}

////////////////////////////////////////////////////////////////////////////////
// Default dlopen, dlsym and dlclose callbacks
//////////////////////////////////////////////
#ifndef _WIN32
static void *LeafDefaultDlopen(Leaf *self, const char *name) {
	return dlopen(name, RTLD_NOW | RTLD_GLOBAL);
}

static void *LeafDefaultDlsym(Leaf *self, void *handle, const char *symbol) {
	return dlsym(handle, symbol);
}

static void LeafDefaultDlclose(Leaf *self, void *handle) {
	dlclose(handle);
}
#else
static void *LeafDefaultDlopen(Leaf *self, const char *name) {
	return NULL;
}

static void *LeafDefaultDlsym(Leaf *self, void *handle, const char *symbol) {
	return NULL;
}

static void LeafDefaultDlclose(Leaf *self, void *handle) {
	return;
}
#endif

////////////////////////////////////////////////////////////////////////////////
// Leaf itself
//////////////

Leaf *LeafInit(const LeafParams *params) {
	/**
	 * Initialise a new instance of Leaf with the given parameters.
	 */
	
	Leaf *self = malloc(sizeof *self);
	
	if (!self) {
		return NULL;
	}
	
	memset(self, 0, sizeof *self);
	
	if (params) {
		self->params = *params;
	}
	
	self->dl_open = LeafDefaultDlopen;
	self->dl_sym = LeafDefaultDlsym;
	self->dl_close = LeafDefaultDlclose;
	
	return self;
}

static void *LeafDlopen(Leaf *self, const char *name) {
	return self->dl_open(self, name);
}

static void *LeafDlsym(Leaf *self, void *handle, const char *name) {
	return self->dl_sym(self, handle, name);
}

static void LeafDlclose(Leaf *self, void *handle) {
	self->dl_close(self, handle);
}

#define LEAF_ALIGN_UP(ADDR, ALIGN) ((ADDR) + ((ALIGN) - ((ADDR) % (ALIGN))))
#define LEAF_ALIGN_DOWN(ADDR, ALIGN) ((ADDR) - ((ADDR) % (ALIGN)))
#define LEAF_MAP_RWX (PROT_READ | PROT_WRITE | PROT_EXEC)
#define LEAF_MAP_PRIVANON (MAP_PRIVATE | MAP_ANONYMOUS)

#ifndef _WIN32
static void *LeafMakeMap(size_t size, size_t alignment)
#else
static void *LeafMakeMap(size_t size, size_t alignment, void **handle)
#endif
{
	/**
	 * Makes a RWX, ANON memory map starting at an address aligned for the given
	 * alignment and that is at least size bytes.
	 * 
	 * Sadly there is no way (that I know of) to directly request aligned pages,
	 * so the next best solution is used: allocated more than is needed and trim
	 * off the unneeded parts using munmap(). Even the Android ELF loader uses
	 * this trick, so I think it's not all that jank at the end of things.
	 */
	
	// Size required if we need to always get at least size bytes of aligned
	// memory.
	const size_t req_size = size + alignment;
	
	// Map memory
#ifndef _WIN32
	void * const addr = mmap(NULL, req_size, LEAF_MAP_RWX, LEAF_MAP_PRIVANON, -1, 0);
#else
	void * const addr = VirtualAlloc(NULL, req_size, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
#endif
	
	if (addr == MAP_FAILED) {
		return MAP_FAILED;
	}
	
	const size_t start_addr = (size_t) addr;
	const size_t end_addr = LEAF_ALIGN_UP(start_addr + req_size, getpagesize());
	
	// Find aligned address of memory within the mapping
	const size_t aligned_addr = LEAF_ALIGN_UP(start_addr, alignment);
	
	// Calculate amount to trim from start and end of the mapping
	// Note that we need to take less from the after portition so we don't
	// accidentially trim off the last page
	const size_t trim_before = aligned_addr - start_addr;
	const size_t trim_after = LEAF_ALIGN_DOWN(alignment - trim_before, getpagesize());
	
	// Unmap parts
#ifndef _WIN32
	if (trim_before) {
		munmap(addr, trim_before);
	}
	
	if (trim_after) {
		munmap((void *) (end_addr - trim_after), trim_after);
	}
#else
	*handle = addr;
#endif
	
	LOG("Map: Start=0x%zx End=0x%zx Aligned=0x%zx TrimBefore=0x%zx TrimAfter=0x%zx\n", start_addr, end_addr, aligned_addr, trim_before, trim_after);
	
	*((int *) aligned_addr) = 0;
	
	// Finally return aligned address
	return (void *) aligned_addr;
}

static void *LeafMakeFixedMap(size_t addr, size_t size) {
	/**
	 * Make an RWX, ANON memory map at a specific fixed address.
	 */
	
#ifndef _WIN32
	return mmap((void *) addr, size, LEAF_MAP_RWX, LEAF_MAP_PRIVANON | MAP_FIXED, -1, 0);
#else
	return VirtualAlloc((void *) addr, size, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
#endif
}

#define LEAF_IN_RANGE(A, X, B) ((X >= A) && (X < B))

void *LeafGetRealAddr(Leaf *self, size_t virt_addr) {
	/**
	 * Get the loaded address for a given virtual address in the binary.
	 */
	
	for (size_t i = 0; i < self->segment_count; i++) {
		const size_t start = self->segments[i].orig_addr;
		const size_t end = self->segments[i].orig_addr + self->segments[i].size;
		
		if (LEAF_IN_RANGE(start, virt_addr, end)) {
			return self->segments[i].addr + (virt_addr - self->segments[i].orig_addr);
		}
	}
	
	return NULL;
}

typedef struct LeafGnuHashTable {
	/**
	 * Structure of a GNU hash table, which has sadly never been formally
	 * specified. What cocks the GNU Corporation are.
	 * 
	 * Keep in mind this uses chains to resolve collisions, so if you are only
	 * fimilar with open addressing based collision resolution you may want to
	 * freshen up on this before hacking on this code.
	 * 
	 * COMMENT: I personally don't like the design of this hash table. I see
	 * the bloom filter as largely useless complexity (how many non-existent
	 * symbol lookups occur in real world apps anyway?) and the lack of an easy
	 * way to find the symbol count is a large fuck you to anyone who wants to
	 * do something actually sane without relying on debug symbols existing.
	 * 
	 * SEE: https://flapenguin.me/elf-dt-gnu-hash
	 * SEE: https://maskray.me/blog/2022-08-21-glibc-and-dt-gnu-hash
	 */
	
	uint32_t num_buckets;
	uint32_t sym_offset;
	uint32_t bloom_size;
	uint32_t bloom_shift;
	unsigned char data[];
	
	// The above entry is provided so it's easier to access the symbol index
	// chain. The actual structure, for anyone curious, is something like:
	// 
	// size_t bloom[bloom_size];
	//     This stores the bloom table bitfield, this is actually pretty sane.
	// 
	// uint32_t buckets[num_buckets];
	//     Stores the starting indexes of the buckets. Really should be named
	//     "bucket_indexes".
	// 
	// uint32_t chain[num_symbols - sym_offset];
	//     Really should be named "buckets". Each entry at some index I
	//     corresponds to a symbol table entry at that same index.* An entry
	//     contains the upper 31 bits of the hash of the symbol name in its
	//     upper 31 bits to speed up name checking, and the lowest bit is set to
	//     1 if the chain ends with this symbol or 0 if the chain continues.
	// 
	// The names of the "chains" and "buckets" are very misleading or at least
	// very ambigous for anyone not fimilar with symbol hashing in ELF. Only
	// buckets are part of the actual hash table. The "chains" just contain the
	// stored hashes of the symbol names, and are used to speed up hashing and
	// determine the end (size) of a bucket.
	// 
	// * Not taking the sym_offset into account. Stated more correctly the chain
	// index for a symbol table index I is I - sym_offset.
} LeafGnuHashTable;

#define BUCKET_PTR(x) ((void *) &x->data[(sizeof(size_t) * x->bloom_size)])
#define CHAIN_PTR(x) ((void *) &x->data[(sizeof(size_t) * x->bloom_size) + (sizeof(uint32_t) * x->num_buckets)])

static size_t LeafSymbolTableLengthFromGnuHash(LeafGnuHashTable *self_) {
	/**
	 * Find the length of a symbol table from a proprietary GNU hash table. We
	 * do this by iterating over the entire hash chain searching for the highest
	 * index.
	 * 
	 * I hope to god it works this time.
	 */
	
	struct LeafGnuHashTable *self = self_;
	uint32_t *buckets = BUCKET_PTR(self);
	uint32_t *chains = CHAIN_PTR(self);
	
	// The highest valid index, as far as we're currently aware
	uint32_t index = 0;
	
	// Find highest bucket starting index
	// TODO: Are these always in order? If so we can search from the back for
	// something much faster, but I don't think they are guaranteed to be
	// that way.
	for (uint32_t i = 0; i < self->num_buckets; i++) {
		if (buckets[i] > index) {
			index = buckets[i];
		}
	}
	
	// IIRC this means none of the buckets had anything
	if (index == 0) {
		return self->sym_offset;
	}
	
	// Find index of last symbol in that chain to get last symbol in table
	for (uint32_t l = 0;; l++) {
		if (chains[(index - self->sym_offset) + l] & 1) {
			index += l + 1;
			break;
		}
	}
	
	return index;
}

#undef BUCKET_PTR
#undef CHAIN_PTR

const uint8_t ELF_SIGNATURE[] = {0x7f, 'E', 'L', 'F'};

static bool LeafIsPositionIndependent(Leaf *self, LeafDyn *dyns);
static void LeafDoRela(Leaf *self, LeafRela *relocs, size_t reloc_count, bool plt_hooking);
static void LeafDoRel(Leaf *self, LeafRel *relocs, size_t reloc_count, bool plt_hooking);
static const char *LeafProcessDynamicSegment(Leaf *self, LeafDyn *dyns);
static void LeafSolveSymbolTable(Leaf *self);

const char *LeafLoad(Leaf *self, LeafStream *stream) {
	// Read header
	self->ehdr = LeafStreamRead(stream, sizeof *self->ehdr);
	
	if (!self->ehdr) {
		return "Failed to read header";
	}
	
	if (memcmp(self->ehdr, ELF_SIGNATURE, 4)) {
		return "Invalid ELF file";
	}
	
	if (self->ehdr->e_ident[EI_CLASS] != LEAF_CURRENT_CLASS) {
		return "Incorrect binary class for this platform";
	}
	
	if (self->ehdr->e_ident[EI_DATA] != 1) {
		return "Big endian is not supported";
	}
	
	if (self->ehdr->e_ident[EI_VERSION] != 1) {
		return "Too new or invalid ELF version";
	}
	
	if (self->ehdr->e_type != ET_EXEC && self->ehdr->e_type != ET_DYN) {
		return "Only executables and shared objects are supported";
	}
	
	// TODO: e_machine
	
	// Program and section headers
	size_t phoff = self->ehdr->e_phoff;
	size_t phentsize = self->ehdr->e_phentsize;
	size_t phnum = self->ehdr->e_phnum;
	
	// Read program headers
	// https://www.sco.com/developers/gabi/2003-12-17/ch5.pheader.html
	self->phdrs = malloc((phnum + 1) * sizeof *self->phdrs);
	
	if (!self->phdrs) {
		return "Failed to alloc phdrs array";
	}
	
	self->phdrs[phnum] = NULL;
	
	LeafStreamSetpos(stream, phoff);
	
	for (size_t i = 0; i < phnum; i++) {
		LeafPhdr *phdr = LeafStreamRead(stream, phentsize);
		
		if (!phdr) {
			return "Failed to read a program header";
		}
		
		self->phdrs[i] = phdr;
	}
	
	// Count the number of LOAD headers (actual segments) so we can malloc()
	// the array of segment info structures.
	size_t segment_count = 0;
	
	for (size_t i = 0; i < phnum; i++) {
		if (self->phdrs[i]->p_type == PT_LOAD) {
			segment_count++;
		}
	}
	
	self->segment_count = segment_count;
	
	// Allocate memory for storing segment structures
	self->segments = malloc(segment_count * sizeof *self->segments);
	
	if (!self->segments) {
		return "Failed to allocate memory for segment information";
	}
	
	// Initialise segment structures, map memory and load segment information
	LeafDyn *dyns = NULL;
	size_t min_vaddr = (size_t)-1;
	size_t max_vaddr = 0;
	size_t max_align = 0;
	bool pie = false;
	
	for (size_t i = 0; i < phnum; i++) {
		LeafPhdr *phdr = self->phdrs[i];
		
		if (phdr->p_type == PT_LOAD) {
			min_vaddr = (phdr->p_vaddr < min_vaddr) ? phdr->p_vaddr : min_vaddr;
			max_vaddr = ((phdr->p_vaddr + phdr->p_memsz) > max_vaddr) ? (phdr->p_vaddr + phdr->p_memsz) : max_vaddr;
			max_align = (phdr->p_align > max_align) ? phdr->p_align : max_align;
		}
		else if (phdr->p_type == PT_DYNAMIC) {
			// TODO: I'd like to ensure the dynamic segment is loaded into
			// memory.
			LeafStreamSetpos(stream, phdr->p_offset);
			dyns = LeafStreamGetptr(stream);
			
			// Get if this is PIC - we need this in order to determine if a
			// static executable is PIE or not
			pie = LeafIsPositionIndependent(self, dyns);
		}
		else if (phdr->p_type == PT_TLS) {
			return "Thread Local Storage is not supported by Leaf";
		}
	}
	
	// This seems to be sufficent for determining if an ELF can be located
	// anywhere in memory, or if it must be placed in a fixed spot. Obviously
	// ET_DYN can be relocated by definition. For executables, this only seems
	// to occur if they have the PIE flag set. It's technically possible for a
	// non-PIE ET_EXEC to contain relative relocations, but that's stupid and
	// no one does it nor should they ever.
	self->fixed = (self->ehdr->e_type == ET_EXEC) && !pie;
	
	LOG("This ELF is a %s\n", (self->ehdr->e_type == ET_DYN) ? "Dynamic Shared Object" : ((pie) ? "Position-Independent Executable" : "Absolute-Address Executable"));
	
	// Make pre-ELF extra size aligned so we don't fuck alignment up :)
	if (self->params.pre_extra_size % max_align) {
		self->params.pre_extra_size += max_align - (self->params.pre_extra_size % max_align);
	}
	
	LOG("Pre-ELF extra size adjusted to 0x%zx\n", self->params.pre_extra_size);
	
	if (self->fixed) {
		self->block_size = max_vaddr - min_vaddr;
		const size_t map_size = self->block_size + self->params.pre_extra_size + self->params.post_extra_size;
		self->block = LeafMakeFixedMap(min_vaddr - self->params.pre_extra_size, map_size);
	}
	else {
		self->block_size = max_vaddr;
		const size_t map_size = self->block_size + self->params.pre_extra_size + self->params.post_extra_size;
		
		if (self->params.load_address) {
			self->block = LeafMakeFixedMap(self->params.load_address - self->params.pre_extra_size, map_size);
		}
		else {
#ifndef _WIN32
			self->block = LeafMakeMap(map_size, max_align);
#else
			self->block = LeafMakeMap(map_size, max_align, &self->block_handle);
#endif
		}
	}
	
	if (self->block == MAP_FAILED) {
		return "Anonymous memory map failed";
	}
	
	// Make block point past pre-ELF extra part
	self->block += self->params.pre_extra_size;
	
	// Load segment contents into memory
	for (size_t i = 0, j = 0; i < phnum; i++) {
		LeafPhdr *phdr = self->phdrs[i];
		
		if (phdr->p_type == PT_LOAD) {
			LeafLoadedSegment *seg = &self->segments[j];
			
			seg->addr = self->fixed ? (void *)phdr->p_vaddr : self->block + phdr->p_vaddr;
			seg->size = phdr->p_memsz;
			seg->orig_addr = phdr->p_vaddr;
			seg->orig_flags = phdr->p_flags;
			
			LOG("Segment %zu  Addr=%p Size=0x%zx OrigAddr=0x%zx\n", j, seg->addr, seg->size, seg->orig_addr);
			
			// Load segment contents, or at least the ones we're supposed to
			LeafStreamSetpos(stream, phdr->p_offset);
			LeafStreamReadInto(stream, phdr->p_filesz, seg->addr);
			
			j++;
		}
	}
	
	if (dyns) {
		const char *status = LeafProcessDynamicSegment(self, dyns);
		
		if (status) {
			return status;
		}
	}
	
	return NULL;
}

static bool LeafIsPositionIndependent(Leaf *self, LeafDyn *dyns) {
	for (size_t i = 0; dyns[i].d_tag != DT_NULL; i++) {
		switch (dyns[i].d_tag) {
			case DT_FLAGS_1: {
				return (dyns[i].d_un.d_val & DF_1_PIE) == DF_1_PIE;
			}
		}
	}
	
	return false;
}

static const char *LeafProcessDynamicSegment(Leaf *self, LeafDyn *dyns) {
	// Get information from dynamic segment
	// WARNING: Lots of unimplemented stuff here, only implemented what's from
	// libsmashhit.so
	const char *strtab = NULL;
	size_t strtab_size;
	
	size_t reloc_types; // HACK the entire handling of reloc types is hacky
	
	void *relocs = NULL;
	size_t reloc_size = 0;
	size_t reloc_ent_size = 0;
	
	void *plt_relocs = NULL;
	size_t plt_relocs_size = 0;
	
	LeafSym *symtab = NULL;
	size_t sym_count = 0;
	size_t sym_ent_size = sizeof(LeafSym);
	
	void **init_array = NULL;
	size_t init_array_size = 0;
	
	void **fini_array = NULL;
	size_t fini_array_size = 0;
	
	for (size_t i = 0; dyns[i].d_tag != DT_NULL; i++) {
		switch (dyns[i].d_tag) {
			case DT_NEEDED: {
				LOG("Leaf: DT_NEEDED 0x%zx\n", (size_t)dyns[i].d_un.d_val);
				// TODO: check if it fails
				self->dl_handles = realloc(self->dl_handles, (self->dl_handle_count + 1) * sizeof *self->dl_handles);
				self->dl_handles[self->dl_handle_count] = (void *) dyns[i].d_un.d_ptr; // we will fix the pointers later
				self->dl_handle_count += 1;
				break;
			}
			case DT_PLTRELSZ: {
				plt_relocs_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_HASH: {
				Elf32_Word *p = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				sym_count = p[1];
				break;
			}
			case DT_GNU_HASH: {
				/**
				 * While the ELF spec states DT_SYMTABSZ is required if the ABI
				 * decides not to provide DT_HASH, this is only a recent
				 * addition and unfortunately does not correct the many
				 * historical binaries that will have DT_GNU_HASH but not
				 * DT_SYMTABSZ, so this is needed. It sucks, but when GNU is
				 * involved that ought to be an expectation.
				 * 
				 * SEE: https://github.com/xinuos/gabi/issues/4
				 */
				LeafGnuHashTable *ght = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				sym_count = LeafSymbolTableLengthFromGnuHash(ght);
				break;
			}
			case DT_SYMTABSZ: {
				sym_count = dyns[i].d_un.d_val / sym_ent_size;
				break;
			}
			case DT_STRTAB: {
				strtab = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_SYMTAB: {
				symtab = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_RELA: {
				relocs = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_RELASZ: {
				reloc_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_RELAENT: {
				reloc_ent_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_STRSZ: {
				strtab_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_SYMENT: {
				sym_ent_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_SYMBOLIC: {
				LOG("Leaf: DT_SYMBOLIC has no meaning for Leaf\n");
				break;
			}
			case DT_REL: {
				relocs = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_RELSZ: {
				reloc_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_RELENT: {
				reloc_ent_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_BIND_NOW: {
				LOG("DT_BIND_NOW has no meaning for Leaf\n");
				break;
			}
			case DT_PLTREL: {
				reloc_types = dyns[i].d_un.d_val;
				break;
			}
			case DT_JMPREL: {
				plt_relocs = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_INIT_ARRAY: {
				init_array = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_FINI_ARRAY: {
				fini_array = LeafGetRealAddr(self, dyns[i].d_un.d_val);
				break;
			}
			case DT_INIT_ARRAYSZ: {
				init_array_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_FINI_ARRAYSZ: {
				fini_array_size = dyns[i].d_un.d_val;
				break;
			}
			case DT_SONAME: {
				break;
			}
			default: {
				LOG("Unknown dynamic section entry: 0x%zx\n", (size_t)dyns[i].d_tag);
				break;
			}
		}
	}
	
	if (!strtab) { return "Could not find string table address"; }
	if (!relocs) { return "Could not find relocs"; }
	if (!symtab) { return "Could not find symbol table address"; }
	if (!plt_relocs) { return "Could not find PLT relocs address"; }
	if (!init_array) { return "Could not find init array address"; }
	if (!fini_array) { return "Could not find fini array address"; }
	if (!sym_count) { return "Could not find number of symbols"; }
	
	// save stuff we might want later
	self->strtab = strtab;
	self->strtab_size = strtab_size;
	self->symtab = symtab;
	self->sym_count = sym_count;
	
	self->reloc_types = reloc_types;
	
	self->relocs = plt_relocs;
	self->reloc_count = reloc_size / reloc_ent_size;
	self->reloc_ent_size = reloc_ent_size;
	
	self->plt_relocs = plt_relocs;
	self->plt_reloc_count = plt_relocs_size / reloc_ent_size;
	
	self->init_array = init_array;
	self->init_count = init_array_size / sizeof(void *);
	
	self->fini_array = fini_array;
	self->fini_count = fini_array_size / sizeof(void *);
	
	// Correct needed library string names
	for (size_t i = 0; i < self->dl_handle_count; i++) {
		((char **) self->dl_handles)[i] += (size_t)strtab;
	}
	
	// Load dependent libraries
	for (size_t i = 0; i < self->dl_handle_count; i++) {
		LOG("Dep lib soname: %s\n", (char *)self->dl_handles[i]);
		
		const char *lib_name = self->dl_handles[i];
		self->dl_handles[i] = LeafDlopen(self, self->dl_handles[i]);
		
		if (!self->dl_handles[i]) {
			if (self->params.flags & LEAF_IGNORE_NEEDED_LIB_ERRORS) {
				LOG("Loading lib failed! Continuing anyways...\n");
			}
			else {
				return LeafSetError(self, "Failed to load dependency %s", lib_name);
			}
		}
	}
	
	// Reloc everything in symbol table, load external symbols
	// TODO Break this out into its own thing
	LeafSolveSymbolTable(self);
	
	// Replace __cxa_atexit with our own dummy
	// TODO: Is this realllly needed?
	LeafSym *p_cxa_atexit_sym = LeafSymbolInfo(self, "__cxa_atexit");
	LeafSym *p_aeabi_atexit_sym = LeafSymbolInfo(self, "__aeabi_atexit");
	
	if (p_cxa_atexit_sym) {
		p_cxa_atexit_sym->st_value = (size_t) &Leaf__cxa_atexit;
	}
	else {
		LOG("Symbol __cxa_atexit not found for replacement\n");
	}
	
	if (p_aeabi_atexit_sym) {
		p_aeabi_atexit_sym->st_value = (size_t) &Leaf__cxa_atexit;
	}
	else {
		LOG("Symbol __aeabi_atexit not found for replacement\n");
	}
	
	// debug: basic dump of symbol table
	// LOG("symbol table after relocs:\n");
	// for (size_t i = 0; i < sym_count; i++) {
	// 	LOG("[%04zu] 0x%016zx %s\n", i, symtab[i].st_value, strtab + symtab[i].st_name);
	// }
	
	// Preform relocations
	size_t reloc_count = reloc_size / reloc_ent_size;
	size_t plt_reloc_count = plt_relocs_size / reloc_ent_size;
	
	// TODO: There can be both.
	if (reloc_types == DT_RELA) {
		LOG("Will preform %zu relocations (DT_RELA)...\n", reloc_count);
		LeafDoRela(self, relocs, reloc_count, false);
		LOG("Will preform %zu relocations (DT_JMPREL)...\n", plt_reloc_count);
		LeafDoRela(self, plt_relocs, plt_reloc_count, false);
	}
	else {
		LOG("Will preform %zu relocations (DT_REL)...\n", reloc_count);
		LeafDoRel(self, relocs, reloc_count, false);
		LOG("Will preform %zu relocations (DT_JMPREL)...\n", plt_reloc_count);
		LeafDoRel(self, plt_relocs, plt_reloc_count, false);
	}
	
	// Call init functions
	if ((self->params.flags & LEAF_DONT_INIT) != LEAF_DONT_INIT) {
		LeafDoInit(self);
	}
	
	return NULL;
}

typedef void *(*X86IRelativeFunc)(void) SYSV_ABI;

#define PLT_IGNORE if (plt_hooking) { break; }

static void LeafDoRela(Leaf *self, LeafRela *relocs, size_t reloc_count, bool plt_hooking) {
	for (size_t i = 0; i < reloc_count; i++) {
		LeafRela *rela = &relocs[i];
		
		void *where = LeafGetRealAddr(self, rela->r_offset);
		
		switch (LeafRelocType(rela->r_info)) {
			// TODO other arches
#ifdef __aarch64__
			case R_AARCH64_RELATIVE: { PLT_IGNORE
				// I think this works (?) since all symbols are zero in my case.
				void *result = LeafGetRealAddr(self, rela->r_addend);
				*((void **)where) = result;
				break;
			}
			case R_AARCH64_GLOB_DAT: PLT_IGNORE /* fallthrough */
			case R_AARCH64_JUMP_SLOT: {
				LeafSym *sym = &self->symtab[LeafRelocSym(rela->r_info)];
				*((size_t *)where) = sym->st_value + rela->r_addend;
				break;
			}
#endif
#ifdef __x86_64__
			case R_X86_64_RELATIVE: { PLT_IGNORE
				void *result = LeafGetRealAddr(self, rela->r_addend);
				*((void **)where) = result;
				break;
			}
			case R_X86_64_IRELATIVE: { PLT_IGNORE
				// R_X86_64_IRELATIVE is similar to R_X86_64_RELATIVE except
				// that the value [...] is the program address returned by the
				// function, which takes no arguments, at the address of the
				// result of the corresponding R_X86_64_RELATIVE relocation.
				void *result = LeafGetRealAddr(self, rela->r_addend);
				result = ((X86IRelativeFunc) result)();
				*((void **)where) = result;
				break;
			}
			case R_X86_64_GLOB_DAT: PLT_IGNORE /* fallthrough */
			case R_X86_64_JUMP_SLOT: {
				LeafSym *sym = &self->symtab[LeafRelocSym(rela->r_info)];
				*((size_t *)where) = sym->st_value + rela->r_addend;
				break;
			}
#endif
			default: {
				LOG("Unknown or unsupported reloc: offset=0x%zx sym=0x%zx type=0x%zx addend=0x%zx\n", (size_t)rela->r_offset, (size_t)LeafRelocSym(rela->r_info), (size_t)LeafRelocType(rela->r_info), (size_t)rela->r_addend);
				break;
			}
		}
	}
}

static void LeafDoRel(Leaf *self, LeafRel *relocs, size_t reloc_count, bool plt_hooking) {
	for (size_t i = 0; i < reloc_count; i++) {
		LeafRel *rel = &relocs[i];
		
		void *where = LeafGetRealAddr(self, rel->r_offset);
		
		switch (LeafRelocType(rel->r_info)) {
			// TODO other arches
#ifdef __arm__
			case R_ARM_RELATIVE: { PLT_IGNORE
				void *result = LeafGetRealAddr(self, *((size_t *) where));
				*((void **)where) = result;
				break;
			}
			case R_ARM_GLOB_DAT: { PLT_IGNORE
				// <place> = (S + A) | T
				LeafSym *sym = &self->symtab[LeafRelocSym(rel->r_info)];
				*((size_t *)where) += (sym->st_value & 1) ? (sym->st_value ^ 1) : sym->st_value;
				*((size_t *)where) |= (LeafSymType(sym->st_info) == STT_FUNC && (sym->st_value & 1)) ? 1 : 0;
				break;
			}
			case R_ARM_JUMP_SLOT: {
				// From the manual for jump slots in REL form:
				// "In a REL form of this relocation the addend, A, is always 0."
				LeafSym *sym = &self->symtab[LeafRelocSym(rel->r_info)];
				*((size_t *) where) = sym->st_value;
				break;
			}
#endif
#ifdef __i386__
			case R_386_COPY: { PLT_IGNORE
				break;
			}
			case R_386_RELATIVE: { PLT_IGNORE
				// B + A
				void *result = LeafGetRealAddr(self, *((size_t *) where));
				*((void **)where) = result;
				break;
			}
			case R_386_GLOB_DAT: { PLT_IGNORE
				// S
				LeafSym *sym = &self->symtab[LeafRelocSym(rel->r_info)];
				*((size_t *)where) = sym->st_value;
				break;
			}
			case R_386_JMP_SLOT: {
				// S
				LeafSym *sym = &self->symtab[LeafRelocSym(rel->r_info)];
				*((size_t *)where) = sym->st_value;
				break;
			}
#endif
			default: {
				LOG("Unknown or unsupported reloc: offset=0x%zx sym=0x%zx type=0x%zx\n", (size_t)rel->r_offset, (size_t)LeafRelocSym(rel->r_info), (size_t)LeafRelocType(rel->r_info));
				break;
			}
		}
	}
}

#undef PLT_IGNORE

void *LeafHookPLT(Leaf *self, const char *symbol, void *hook) {
	/**
	 * Really bad PLT hooking support.
	 */
	
	LeafSym *sym = LeafSymbolInfo(self, symbol);
	
	if (sym) {
		void *original = (void *) sym->st_value;
		
		sym->st_value = (LeafAddr) hook;
		
		if (self->reloc_types == DT_REL) {
			LeafDoRel(self, self->plt_relocs, self->plt_reloc_count, true);
		}
		else if (self->reloc_types == DT_RELA) {
			LeafDoRela(self, self->plt_relocs, self->plt_reloc_count, true);
		}
		
		return original;
	}
	
	return NULL;
}

#ifdef LEAF_NEW_RELOCS_CODE

/**
 * This code is designed to better support PLT hooking and to be more generic
 * but it hasn't been tested and debugged yet.
 */

#define OFFSET (((LeafRela *)(relocs))->r_offset)
#define INFO (((LeafRela *)(relocs))->r_info)
#define ADDEND ((reloc_type == DT_RELA) ? (((LeafRela *)(relocs))->r_addend) : (LeafAddend)(*where))

// Symbol only relocation runs which occur after PLT is hooked avoid
// doing relocations that don't involve symbols
#define NON_SYMBOL if (flags & LEAF_RELOC_SYMBOL_ONLY) break

static void LeafPreformRelocations(Leaf *self, uint32_t reloc_type, size_t reloc_ent_size, void *relocs, size_t reloc_count, LeafRelocatorFlags flags) {
	for (size_t i = 0; i < reloc_count; i++) {
		void ** const where = LeafGetRealAddr(self, OFFSET);
		
		switch (LeafRelocType(INFO)) {
#ifdef __arm__
			case R_ARM_RELATIVE: {
				NON_SYMBOL;
				*((void **)where) = LeafGetRealAddr(self, ADDEND);
				break;
			}
			case R_ARM_GLOB_DAT: {
				// <place> = (S + A) | T
				LeafSym *sym = &self->symtab[LeafRelocSym(INFO)];
				*((size_t *)where) += (sym->st_value & 1) ? (sym->st_value ^ 1) : sym->st_value;
				*((size_t *)where) |= (LeafSymType(sym->st_info) == STT_FUNC && (sym->st_value & 1)) ? 1 : 0;
				break;
			}
			case R_ARM_JUMP_SLOT: {
				// From the manual for jump slots in REL form:
				// "In a REL form of this relocation the addend, A, is always 0."
				LeafSym *sym = &self->symtab[LeafRelocSym(INFO)];
				*((size_t *) where) = sym->st_value;
				break;
			}
#endif
#ifdef __i386__
			case R_386_COPY: {
				// TODO
				break;
			}
			case R_386_RELATIVE: {
				// B + A
				NON_SYMBOL;
				*((void **)where) = LeafGetRealAddr(self, ADDEND);;
				break;
			}
			case R_386_GLOB_DAT:
			case R_386_JMP_SLOT: {
				// S
				LeafSym *sym = &self->symtab[LeafRelocSym(INFO)];
				*((size_t *)where) = sym->st_value;
				break;
			}
#endif
#ifdef __aarch64__
			case R_AARCH64_RELATIVE: {
				NON_SYMBOL;
				// I think this works (?) since all symbols are zero in my case.
				*((void **)where) = LeafGetRealAddr(self, ADDEND);
				break;
			}
			case R_AARCH64_GLOB_DAT:
			case R_AARCH64_JUMP_SLOT: {
				const LeafSym * const sym = &self->symtab[LeafRelocSym(INFO)];
				*((size_t *)where) = sym->st_value + ADDEND;
				break;
			}
#endif
#ifdef __x86_64__
			case R_X86_64_RELATIVE: {
				NON_SYMBOL;
				*((void **)where) = LeafGetRealAddr(self, ADDEND);
				break;
			}
			case R_X86_64_IRELATIVE: {
				NON_SYMBOL;
				// R_X86_64_IRELATIVE is similar to R_X86_64_RELATIVE except
				// that the value [...] is the program address returned by the
				// function, which takes no arguments, at the address of the
				// result of the corresponding R_X86_64_RELATIVE relocation.
				void *result = LeafGetRealAddr(self, ADDEND);
				result = ((X86IRelativeFunc) result)();
				*((void **)where) = result;
				break;
			}
			case R_X86_64_GLOB_DAT:
			case R_X86_64_JUMP_SLOT: {
				LeafSym *sym = &self->symtab[LeafRelocSym(INFO)];
				*((size_t *)where) = sym->st_value + ADDEND;
				break;
			}
#endif
			default: {
				LOG("Unknown or unsupported reloc: offset=0x%zx sym=0x%zx type=0x%zx\n", (size_t)OFFSET, (size_t)LeafRelocSym(INFO), (size_t)LeafRelocType(INFO));
				break;
			}
		}
		
		relocs += reloc_ent_size;
	}
}

#undef OFFSET
#undef INFO
#undef ADDEND
#undef NON_SYMBOL

#endif // LEAF_NEW_RELOCS_CODE

void LeafSolveSymbolTable(Leaf *self) {
	LOG("Have %zd symbols, fixing up symbol table...\n", self->sym_count);
	
	for (size_t i = 1; i < self->sym_count; i++) {
		LeafSym *sym = &self->symtab[i];
		
		switch (sym->st_shndx) {
			case SHN_ABS: {
				// "The symbol has an absolute value that will not change
				// because of relocation."
				break;
			}
			case SHN_COMMON: {
				LOG("Symbol with SHN_COMMON, is this the 90s!?\n");
				break;
			}
			case SHN_UNDEF: {
				// resolve the symbol in the dumest way possible
				// TODO: also probably not technically correct since ELF has
				// stricter search order requirements than this but
				// whatever, it works for now.
				const char *symbol_name = self->strtab + sym->st_name;
				
				for (size_t j = 0; j < self->dl_handle_count; j++) {
					if (self->dl_handles[j] != NULL) {
						void *symbol_value = LeafDlsym(self, self->dl_handles[j], symbol_name);
						
						if (symbol_value) {
							sym->st_value = (LeafAddr) symbol_value;
							break;
						}
					}
				}
				
				if (sym->st_value) {
					// LOG("Found symbol '%s' at <0x%zx>\n", symbol_name, sym->st_value);
				}
				else {
					LOG("Warning: External symbol named '%s' not found.\n", symbol_name);
				}
				
				break;
			}
			default: {
				// not a special case, just relocate to it's loaded address
				sym->st_value = (LeafAddr) LeafGetRealAddr(self, sym->st_value);
				break;
			}
		}
	}
}

typedef void (*InitFunc)(void) SYSV_ABI;

void LeafDoInit(Leaf *self) {
	LOG("Calling %zu init functions...\n", self->init_count);
	
	for (size_t i = 0; i < self->init_count; i++) {
		InitFunc func = (InitFunc) self->init_array[i];
		
		LOG("Func addr: <%p>\n", (void *) func);
		
		if (func) {
			func();
		}
	}
}

const char *LeafLoadFromBuffer(Leaf *self, void *contents, size_t length) {
	/**
	 * Returns a string containing details of the error that occured, or NULL
	 * on success
	 */
	
	LeafStream *stream = LeafStreamInit(contents, length);
	if (!stream) {
		return "Failed to allocate LeafStream";
	}
	const char *status = LeafLoad(self, stream);
	LeafStreamFree(stream);
	
	return status;
}

#ifndef LEAF_NO_STDIO
static char *LeafMakeLabelFromFileName(const char *path) {
	const char *filename = path + strlen(path);
	
	while (filename != path) {
#ifndef _WIN32
		if (*(filename-1) == '/')
#else
		if (*(filename-1) == '/' || *(filename-1) == '\\')
#endif
		{
			break;
		}
		else {
			filename--;
		}
	}
	
	return strdup(filename);
}

const char *LeafLoadFromFile(Leaf *self, const char *path) {
	FILE *file = fopen(path, "rb");
	
	if (!file) {
		return "Could not open file";
	}
	
	fseek(file, 0, SEEK_END);
	long length = ftell(file);
	fseek(file, 0, SEEK_SET);
	
	uint8_t *data = malloc(length);
	
	if (!data) {
		fclose(file);
		return "Failed to allocate data";
	}
	
	if (fread(data, 1, length, file) != length) {
		fclose(file); free(data);
		return "Failed to read data";
	}
	
	fclose(file);
	
	const char *error = LeafLoadFromBuffer(self, data, length);
	
	free(data);
	
	if (!error) {
		// Note that we don't really care if this fails - we use a fallback
		// string if needed.
		self->label = LeafMakeLabelFromFileName(path);
	}
	
	return error;
}
#endif

void *LeafGetEntryPoint(Leaf *self) {
	/**
	 * Get the entry point for this ELF.
	 */
	
	return (void *) self->ehdr->e_entry;
}

void *LeafSymbolAddr(Leaf *self, const char *symbol_name) {
	/**
	 * Find the address of the given symbol.
	 * 
	 * TODO: hash table
	 */
	
	for (size_t i = 0; i < self->sym_count; i++) {
		if (strcmp(self->strtab + self->symtab[i].st_name, symbol_name) == 0) {
			return (void *) self->symtab[i].st_value;
		}
	}
	
	return NULL;
}

LeafSym *LeafSymbolInfo(Leaf *self, const char *symbol_name) {
	/**
	 * Find the info for the given symbol.
	 * 
	 * TODO: hash table
	 */
	
	for (size_t i = 0; i < self->sym_count; i++) {
		if (strcmp(self->strtab + self->symtab[i].st_name, symbol_name) == 0) {
			return &self->symtab[i];
		}
	}
	
	return NULL;
}

bool LeafGetAddrInfo(Leaf *self, LeafAddrInfo *info, const void *address) {
	/**
	 * If the given address points to part of the loaded binary, then this
	 * function gets information about the symbol that correlates with
	 * that address, or failing that, the offset from the base address.
	 * This is useful for backtraces.
	 */
	
	const size_t addr = (size_t) address;
	
	if ((addr >= (size_t) self->block) && (addr < (size_t)(self->block + self->block_size))) {
		for (size_t i = 0; i < self->sym_count; i++) {
			const size_t start = self->symtab[i].st_value;
			const size_t end = start + self->symtab[i].st_size;
			
			if (addr >= start && addr < end) {
				info->name = self->strtab + self->symtab[i].st_name;
				info->offset = addr - start;
				info->symbol = &self->symtab[i];
				return true;
			}
		}
		
		info->name = self->label ? self->label : "<binary>";
		info->offset = addr - ((size_t) self->block);
		info->symbol = NULL;
		return true;
	}
	
	info->name = "";
	info->offset = 0;
	info->symbol = NULL;
	return false;
}

void *LeafGetSegment(Leaf *self, int64_t index, size_t *segment_size) {
	/**
	 * Get information about segments in the ELF. The index can be either an
	 * index from 0 (the first segment) to one less than the number of segments
	 * (for the last segment) for regular segments, or the special values
	 * LEAF_EXTRA_PRE and LEAF_EXTRA_POST for user pre- and post-ELF extra
	 * data areas respectively.
	 * 
	 * If the segment size is not needed, it can be set to NULL.
	 * 
	 * If the index is invalid, this returns NULL and sets segment_size to 0.
	 */
	
	void *ptr = NULL;
	size_t size = 0;
	
	if (index >= 0 && index < self->segment_count) {
		ptr = self->segments[index].addr;
		size = self->segments[index].size;
	}
	else if (index == LEAF_EXTRA_PRE) {
		ptr = self->block - self->params.pre_extra_size;
		size = self->params.pre_extra_size;
	}
	else if (index == LEAF_EXTRA_POST) {
		ptr = self->block + self->block_size;
		size = self->params.post_extra_size;
	}
	
	if (segment_size) {
		*segment_size = size;
	}
	
	return ptr;
}

typedef void (*FiniFunc)(void) SYSV_ABI;

void LeafFinish(Leaf *self) {
	/**
	 * Use LeafFree() unless you are probably just going to rely on exiting the
	 * app to free the ELF data. This is fine for use in an atexit() handler
	 * with a global variable.
	 */
	
	LOG("Calling %zu fini functions...\n", self->fini_count);
	
	// remember: run them backwards
	for (size_t i = 1; i <= self->fini_count; i++) {
		FiniFunc func = (FiniFunc) self->fini_array[self->fini_count - i];
		
		LOG("Func addr: <%p>\n", (void *) func);
		
		if (func) {
			func();
		}
	}
}

void LeafFree(Leaf *self) {
	/**
	 * Free a loaded binary and any associated resources
	 */
	
	// Call fini funcs
	LeafFinish(self);
	
	// Close and free dl_handles
	for (size_t i = 0; i < self->dl_handle_count; i++) {
		if (self->dl_handles[i]) {
			LeafDlclose(self, self->dl_handles[i]);
		}
	}
	
	free(self->dl_handles);
	
	// Free program headers
	for (size_t i = 0; self->phdrs[i] != NULL; i++) {
		free(self->phdrs[i]);
	}
	
	free(self->phdrs);
	
	// Unmap segments and info structures
#ifndef _WIN32
	munmap(self->block - self->params.pre_extra_size, self->block_size + self->params.pre_extra_size + self->params.post_extra_size);
#else
	VirtualFree(self->block_handle ? self->block_handle : self->block, 0, MEM_RELEASE);
#endif
	
	free(self->segments);
	free(self->label);
	
	// Everything else is just a pointer to something in the loaded program
	// memory...
	
	// Free own memory
	free(self);
	
	return;
}

#endif // LEAF_IMPLEMENTATION
#endif // LEAF_HEADER
