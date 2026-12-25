/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_cxxrt.cpp                        =<-
->==================================================<-

operator new and delete for libsidplayfp, on sp_alloc() and sp_free().
Built into the class and the host tests alike, so the tests run the same
allocations.

Without memory, new throws "out of memory" with sp_throw(), as there are
no exceptions to throw std::bad_alloc with. That happens only while a
tune or player is set up (sp_rt.h), and fails the setup.
*/

#include <new>
#include <cstddef>
#include <cstring>

#include "sp_rt.h"

const char sp_err_no_memory[] = "out of memory";

static void *sp_new(std::size_t size)
{
   void *p = sp_alloc(size ? size : 1);

   if (!p) sp_throw(sp_err_no_memory);
   return p;
}

void *operator new(std::size_t size)
{
   return sp_new(size);
}

void *operator new[](std::size_t size)
{
   return sp_new(size);
}

void *operator new(std::size_t size, const std::nothrow_t &) noexcept
{
   return sp_alloc(size ? size : 1);
}

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
   return sp_alloc(size ? size : 1);
}

void operator delete(void *ptr) noexcept
{
   sp_free(ptr);
}

void operator delete[](void *ptr) noexcept
{
   sp_free(ptr);
}

void operator delete(void *ptr, std::size_t) noexcept
{
   sp_free(ptr);
}

void operator delete[](void *ptr, std::size_t) noexcept
{
   sp_free(ptr);
}

/* malloc() for libsidplayfp's C files, see sp_cmalloc.h */

extern "C" void *sp_xmalloc(std::size_t size)
{
   return sp_new(size);
}

extern "C" void *sp_xcalloc(std::size_t n, std::size_t size)
{
   void *p;

   if (size && (n > (std::size_t)-1 / size)) sp_throw(sp_err_no_memory);
   p = sp_new(n * size);
   std::memset(p, 0, n * size);
   return p;
}
