#pragma once
#include <type_traits>
#include <cstring>
#include <cstdint>

// One post-cache frame in the manual I audit. No client memory is dereferenced.
// Pointer values are opaque on the host. A separate resource dump would be
// necessary for replay. Keep the stream independent of the iOS CPU ABI.
namespace island::capture {
inline FILE *file;
inline unsigned count;
inline void boundary(){
    if(file){
        fprintf(file,"end %u\n",count);
        fclose(file);
        file=nullptr;
        fprintf(stderr,"gles capture %u\n",count);
    }
    if(audit::active && audit::frame==2){
        file=fopen("/var/tmp/thug2-glprobe-v1.txt","wx");
        if(file)fprintf(file,"gles1\n");
    }
}
template<class T> void scalar(T v){
    if constexpr(std::is_pointer_v<T>) fprintf(file," p%08x",unsigned(reinterpret_cast<uintptr_t>(v)));
    else if constexpr(std::is_floating_point_v<T>){
        float f=v;
        unsigned bits;
        memcpy(&bits,&f,4);
        fprintf(file," f%08x",bits);
    }else fprintf(file," %c%08x",sizeof(T)==1?'b':std::is_signed_v<T>?'i':'u',unsigned(v));
}
template<class... A> void emit(const char *name,void(*)(A...),std::type_identity_t<A>... args){
    fprintf(file,"%u %s",audit::phase,name+2);
    (scalar(args),...);
    fputc('\n',file);
    ++count;
}
template<class Signature,class F,class... A>
inline void send(const char *name,Signature signature,F fn,A... a){
    if(file && !dry)emit(name,signature,a...);
    fn(a...);
}
}
#define ISLAND_CAPTURE(name,fn,...) ::island::capture::send(#name,name,fn,__VA_ARGS__)
