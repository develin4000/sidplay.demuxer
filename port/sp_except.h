/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_except.h                         =<-
->==================================================<-

Exceptions for libsidplayfp built without them (-fno-exceptions), as the
MorphOS class has no C++ runtime to unwind the stack.

libsidplayfp throws only a message (loadError, configError), and only while
a tune is loaded or a player is set up. Those throws become sp_throw(msg),
which jumps back to the innermost SP_TRY with __builtin_setjmp/longjmp.
Destructors of the objects in between don't run: what they would free
belongs to the memory pool of the tune or player being set up (sp_rt.h),
and goes when the pool is deleted.

    SP_TRY
        ...code that may call sp_throw()...
    SP_CATCH(msg)
        ...msg is the message thrown...
    SP_END

Don't leave an SP_TRY block with return, break or goto: its handler would
stay on the chain. Locals changed in it and read in SP_CATCH need volatile.
*/

#ifndef SP_EXCEPT_H
#define SP_EXCEPT_H

#ifdef __cplusplus
extern "C" {
#endif

struct sp_handler
{
   void *sp_jmp_[5];                 /* __builtin_setjmp buffer */
   const char *sp_msg_;              /* the message thrown */
   struct sp_handler *sp_prev_;      /* next handler out */
};

/* The current task's chain of handlers, innermost first (sp_rt.cpp). */
/* The members end in _ so SP_CATCH's argument can't be one of them.  */
struct sp_handler **sp_handlers(void);

/* Throws 'msg' to the innermost handler. With none, it's a fatal error. */
__attribute__((noreturn)) void sp_throw(const char *msg);

#ifdef __cplusplus
}
#endif

#define SP_TRY \
   { \
      struct sp_handler sp_h_; \
      sp_h_.sp_prev_ = *sp_handlers(); \
      *sp_handlers() = &sp_h_; \
      if (__builtin_setjmp(sp_h_.sp_jmp_) == 0) \
      {

#define SP_CATCH(msg) \
         *sp_handlers() = sp_h_.sp_prev_; \
      } \
      else \
      { \
         const char *msg = sp_h_.sp_msg_; \
         (void)msg;

#define SP_END \
      } \
   }

#endif
