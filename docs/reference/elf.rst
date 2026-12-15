===============
Leaf ELF Loader
===============

Leaf is a loader for ELF executables, primarily meant for mod loaders.

Setting Up Leaf
===============

For GNU/Linux and Android
-------------------------

For GNU/Linux, Android and other UNIX-like operating systems, you can use Leaf
like any other single header library.

For Windows
-----------

On Windows you will need to either include your own ``elf.h`` or use the
:c:macro:`LEAF_INCLUDE_ELF_HEADER` macro and copy ``leaf_elf.h`` alongside
Leaf itself. For example:

.. code:: c
   
   #define LEAF_INCLUDE_ELF_HEADER
   #define LEAF_IMPLEMENTATION
   #include "leaf.h"

Note that MSVC is **not supported** since it cannot generate function calls
using the System V calling convention on x86 and x86_64.

Supported Platforms
===================

Leaf is supported primarily on Android, where it was initially invented to
bypass restrictions on code modification in newer versions for mod loaders
on aarch32 and aarch64. Since then, it has gained support for GNU/Linux and even
Windows as well as support for loading on x86 and amd64.

Please note that the support for Windows is limited by design, and you will
have to provide your own compatibility layer for your binary. Also note that
Android and GNU/Linux binaries are not compatible without a compatiblity layer,
even if they are compiled on the same architecture.

Configuration
=============

You can use these macros to configure Leaf.

.. c:macro:: LEAF_NO_LOGGING
   
   Disable Leaf's debug logging.

.. c:macro:: LEAF_INCLUDE_ELF_HEADER
   
   This will cause Leaf to ``#include "leaf_elf.h"`` on platforms where there is
   no system ``elf.h``. Note that leaf_elf.h should be copied alongside leaf.h in
   this case.

.. c:macro:: LEAF_NO_STDIO
   
   Disables functions that require the standard IO library to be present.

Functions
=========

.. c:function:: Leaf *LeafInit(const LeafParams *params)
   
   Create and configure a Leaf context. :expr:`params` may be :expr:`NULL`.

.. c:function:: const char *LeafLoadFromBuffer(Leaf *self, void *contents, size_t length)
   
   Load an ELF from a buffer containing its contents.

.. c:function:: const char *LeafLoadFromFile(Leaf *self, const char *path)
   
   Load an ELF from a file.
   
   .. admonition:: Availability
      
      This function is not available if :macro:`LEAF_NO_STDIO` is set.

.. c:function:: void LeafDoInit(Leaf *self)
   
   Call the functions in the ``.init_array`` section. You should only do this if
   you created the Leaf context with :enum:`LEAF_DONT_INIT`.

.. c:function:: void *LeafGetEntryPoint(Leaf *self)
   
   For executables, get the entry point from the ELF header.

.. c:function:: void *LeafSymbolAddr(Leaf *self, const char *symbol_name)
   
   Return the address of the symbol identified by :expr:`symbol_name`.

.. c:function:: LeafSym *LeafSymbolInfo(Leaf *self, const char *symbol_name)
   
   Return a pointer to an entry in the symbol table which describe the symbol
   with the given name.

.. c:function:: void *LeafGetRealAddr(Leaf *self, size_t virt_addr)
   
   Translate a virtual address in the binary into a load address.

.. c:function:: void *LeafGetSegment(Leaf *self, int64_t index, size_t *segment_size)
   
   Get a pointer to the start of the segment at the given index. If
   :expr:`segment_size` is not NULL, then the size of the segment in bytes is
   written to the :expr:`size_t` it points to.
   
   The index may also be one of :macro:`LEAF_EXTRA_PRE` or :macro:`LEAF_EXTRA_POST`.

.. c:function:: void LeafFree(Leaf *self)
   
   Free a Leaf context and unload the ELF.
