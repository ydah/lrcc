# Strip SDK extensions and select the inode layout for the unaliased stat symbol.
def darwin_preprocess(src, file, flags)
  system("clang", "-arch", "x86_64", "-std=c17", "-Iinclude", "-w", *flags,
         "-E", "-U__GNUC__", "-D_VA_LIST_T", "-include", "stdarg.h", "-D_FORTIFY_SOURCE=0", "-D_DARWIN_NO_64_BIT_INODE",
         "-D_Nullable=", "-D_Nonnull=", "-D_Null_unspecified=", "-D__restrict=restrict",
         "-D__attribute__(x)=", "-D__asm(x)=", "-D__asm__(x)=", "-D__inline=inline", "-D__builtin_expect(x,y)=(x)",
         "-fno-blocks", src, "-o", file, exception: true)
end
