// Frozen visible set only. Build once outside timing, reuse identical index ranges
// for the separate and merged paths. Dynamic objects remain in the usual queue.
namespace {
struct ArchPage {
    Page page;
    std::vector<Range> ranges;
    GLuint vb{}, ib{};
};
struct ArchSet {
    std::vector<ArchPage> pages;
    std::vector<unsigned> original,rest;
    bool prepared{};
};
}
void archPass(std::vector<unsigned>& order, std::span<MeshRef* const> list,
              const std::vector<uint32_t>& movers,unsigned key){
    namespace a=island::arch;
    static std::vector<ArchSet> sets;
    a::cleanup=[]{
        for(auto& set:sets)for(auto& page:set.pages){
            if(page.vb)glDeleteBuffers(1,&page.vb);
            if(page.ib)glDeleteBuffers(1,&page.ib);
        }
        sets.clear();
    };
    if(sets.size()<=key)sets.resize(key+1);
    auto& set=sets[key];
    if(!set.prepared){
        set.original=order;
        for(auto i:order){
            auto& m=*list[i];
            auto add=[&]{
                if((movers[i>>5]&(1u<<(i&31))) || m.vertex_buffer_count()!=1 ||
                    m.per_vertex_data() || m.per_vertex_bytes() || m.billboard() ||
                    m.primitive_type()!=unsigned(GpuPrimitive::kTriangleStrip) ||
                    (m.fvf()&14)!=kFvfXyz || m.unknown98!=-1 || m.unknown48() || beyond_clip_distance(&m))return false;
                auto* vb=m.vertex_store(0);auto* ib=m.index_buffers()[0];
                if(!vb||!ib||!vb->buffer()||!ib->buffer())return false;
                auto& b=*vb->buffer();auto& inds=*ib->buffer();
                unsigned off=vb->arena_offset(),len=m.index_counts()[0];
                if(b.locked||inds.locked||off>b.data.size()||inds.format!=gpu_value::kFormatIndex16||
                   len>inds.data.size()/2)return false;
                MeshView v{std::span<const uint8_t>(b.data).subspan(off),
                   {reinterpret_cast<const uint16_t*>(inds.data.data()),len},m.vertex_count(),m.stride(),0,0};
                if(set.pages.empty()||set.pages.back().page.vertex_count()+v.count>Page::capacity)
                    set.pages.emplace_back();
                auto& item=set.pages.back();Range range{};
                if(!item.page.append(v,range))return false;
                item.ranges.push_back(range);
                return true;
            };
            if(!add())set.rest.push_back(i);
        }
        set.prepared=true;
    }
    if(set.original!=order){++island::errors;return;}
    order=set.rest;
    if(set.pages.empty())return;
    static GLuint program{};
    if(!program){
        auto vs=gles::compile_shader(GL_VERTEX_SHADER,R"(
            attribute highp vec3 xyz;
            uniform highp mat4 clip;
            uniform highp float flip;
            void main(){highp vec4 p=clip*vec4(xyz,1.0);gl_Position=vec4(p.x,p.y*flip,2.0*p.z-p.w,p.w);})");
        auto fs=gles::compile_shader(GL_FRAGMENT_SHADER,"void main(){gl_FragColor=vec4(0.5,0.6,0.7,1.0);}");
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);
        glBindAttribLocation(program,0,"xyz");glLinkProgram(program);glDeleteShader(vs);glDeleteShader(fs);
        GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);
        if(!ok){++island::errors;return;}
    }
    finish();end_objects();
    View v{};auto& driver=world_backend();
    if(!current_view(v)||!driver.begin(v)){++island::errors;return;}
    glstate::useProgram(program);
    static GLint clip=glGetUniformLocation(program,"clip"), flip=glGetUniformLocation(program,"flip");
    gles::upload_transform(clip,v.world.data(),v.view.data(),v.projection.data(),-1);
    glUniform1f(flip,v.inverted?-1.f:1.f);
    glstate::capability(GL_CULL_FACE,false);
    glstate::attribute(0,true);glstate::attribute(1,false);glstate::attribute(2,false);
    for(auto& item:set.pages){
        auto& p=item.page;
        if(p.indices.empty())continue;
        bool upload=!item.vb;
        if(upload){glGenBuffers(1,&item.vb);glGenBuffers(1,&item.ib);}
        glstate::bindBuffer(GL_ARRAY_BUFFER,item.vb);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER,item.ib);
        if(upload){
            glBufferData(GL_ARRAY_BUFFER,p.vertices.size()*sizeof(Vertex),p.vertices.data(),GL_STATIC_DRAW);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,p.indices.size()*2,p.indices.data(),GL_STATIC_DRAW);
        }
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
        a::pieces+=item.ranges.size();a::tris+=p.indices.size()/3;
        if(a::test==a::merged){
            glDrawElements(GL_TRIANGLES,p.indices.size(),GL_UNSIGNED_SHORT,nullptr);
            ++a::drawsFlat;
        }else for(auto range:item.ranges){
            glDrawElements(GL_TRIANGLES,range.count,GL_UNSIGNED_SHORT,reinterpret_cast<void*>(uintptr_t(range.first)*2));
            ++a::drawsFlat;
        }
    }
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);glstate::bindBuffer(GL_ARRAY_BUFFER,0);
    driver.end();
}
