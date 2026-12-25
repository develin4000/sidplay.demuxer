/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_cxx_morphos.cpp                  =<-
->==================================================<-

The parts of the C++ runtime libsidplayfp needs, for a class linked
without libstdc++ and libsupc++ (built with exceptions, they would bring
in the unwinder and the C library). Compiled with -fno-exceptions.

- std::string: its members, instantiated here.
- The std::__throw_... functions the library templates call on a bad
  argument or size: they throw the message with sp_throw().
- Guards for function-local statics, on an exec semaphore.
- __cxa_pure_virtual.

The red-black tree functions std::map and std::set use come from
libstdc++'s tree.o, which needs nothing else.
*/

#include <string>
#include <bits/functexcept.h>
#include <cstdarg>

#include "sp_rt.h"

template class std::basic_string<char>;

namespace std
{
   void __throw_bad_alloc()                    { sp_throw(sp_err_no_memory); }
   void __throw_bad_array_new_length()         { sp_throw(sp_err_no_memory); }
   void __throw_length_error(const char *msg)  { sp_throw(msg ? msg : "length error"); }
   void __throw_logic_error(const char *msg)   { sp_throw(msg ? msg : "logic error"); }
   void __throw_out_of_range(const char *msg)  { sp_throw(msg ? msg : "out of range"); }
   void __throw_invalid_argument(const char *msg) { sp_throw(msg ? msg : "invalid argument"); }

   void __throw_out_of_range_fmt(const char *fmt, ...)
   {
      sp_throw(fmt ? fmt : "out of range");
   }
}

extern "C"
{
   /* function-local statics, guards (sp_rt_morphos.c) */

   void sp_guard_lock(void);
   void sp_guard_unlock(void);

   int __cxa_guard_acquire(long long *guard)
   {
      if (*(volatile char*)guard) return 0;
      sp_guard_lock();
      if (*(volatile char*)guard)
      {
         sp_guard_unlock();
         return 0;
      }
      return 1;                     /* the caller constructs, holding the lock */
   }

   void __cxa_guard_release(long long *guard)
   {
      *(volatile char*)guard = 1;
      sp_guard_unlock();
   }

   void __cxa_guard_abort(long long *guard)
   {
      (void)guard;
      sp_guard_unlock();
   }

   void __cxa_pure_virtual(void)
   {
      sp_fatal("pure virtual function called");
   }
}
