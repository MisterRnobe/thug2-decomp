// These copies live only for a frozen tick. Never replace the original image
// or its wrap/opacity metadata. No texture allocation in measured blocks.
struct SmallImage { GLuint name{}; GLenum s{}, t{}; };
static std::unordered_map<GLuint,SmallImage> copies;
bool bindHalf(Image& img,bool u,bool v){
    namespace mp=island::matprobe;
    auto& d=img.desc;
    if(!img.texture || img.framebuffer || img.dirty || img.levels.empty() ||
       !d.width || !d.height || (d.width==1 && d.height==1) ||
       img.levels[0].bytes.empty() || img.levels[0].locked || img.levels[0].gpu_modified)return false;
    auto& copy=copies[img.texture];
    if(!copy.name){
        auto layout=metal::format_layout(d.format);
        auto pitch=metal::blocks(d.width,layout)*layout.source_bytes;
        texel::Image rgba;
        if(!texel::decode(d.format,d.width,d.height,img.levels[0].bytes,pitch,&rgba) || rgba.empty())return false;
        unsigned w=std::max(1u,unsigned(d.width)/2),h=std::max(1u,unsigned(d.height)/2);
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            unsigned a=2*y*d.width+2*x,b=a+(d.width>1),c=a+(d.height>1?d.width:0),e=c+(d.width>1);
            for(unsigned k=0;k<4;++k){
                auto& p=rgba.texels;
                p[y*w+x][k]=(unsigned(p[a][k])+p[b][k]+p[c][k]+p[e][k]+2)/4;
            }
        }
        glGenTextures(1,&copy.name);
        glstate::bindTexture(GL_TEXTURE_2D,copy.name);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.texels.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        ++mp::created;mp::oldPixels+=d.width*d.height;mp::newPixels+=w*h;
        mp::releaseCopies=[]{
            for(auto& item:copies)if(item.second.name)glstate::deleteTextures(1,&item.second.name);
            copies.clear();
        };
    }else glstate::bindTexture(GL_TEXTURE_2D,copy.name);
    const bool pot=!(d.width&(d.width-1)) && !(d.height&(d.height-1));
    GLenum s=pot && u?GL_REPEAT:GL_CLAMP_TO_EDGE,t=pot && v?GL_REPEAT:GL_CLAMP_TO_EDGE;
    if(s!=copy.s){glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,s);copy.s=s;}
    if(t!=copy.t){glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,t);copy.t=t;}
    return true;
}
