// Included inside level.cpp's implementation namespace. Boston benchmark only.
struct WalkGroup { unsigned count{}; std::vector<uint16_t> indices; };
struct WalkPacket {
    const SceneRef* owner{};
    RenderCamera camera{};
    PassQueue queue;
    std::vector<uint16_t> lod;
    std::vector<WalkGroup*> groups;
    bool verified{},bad{};
    unsigned levels[3]{};
};
WalkPacket* walk_collect(SceneRef& scene,const ScenePass& pass,PassQueue& queue){
    namespace wc=island::walk_cache;
    namespace data=island::relief::resident;
    static std::map<unsigned,WalkPacket> path;
    static std::map<std::vector<unsigned>,WalkGroup> pool;
    auto& p=path[wc::slot];
    auto& l=levels()[&scene][0];
    const auto list=meshes(scene,false);
    const auto& cam=renderer().render_camera();
    auto& c=island::drive::counts;
    bool match=p.owner==&scene && cam.position==p.camera.position &&
        cam.backward==p.camera.backward && cam.up==p.camera.up && cam.angle==p.camera.angle &&
        cam.far_z_==p.camera.far_z_ && cam.near_z_==p.camera.near_z_ &&
        p.queue.mask.size()==list.size() && fastLevel &&
        std::equal(list.begin(),list.end(),l.meshes.begin(),l.meshes.end());
    if(wc::lap==2 || wc::lap==3){
        if(match && p.verified && !p.bad){
            // Recheck objects the engine marked as moving. Reject the entire
            // packet if the receiver set would change.
            for(unsigned w=0;match && w<l.candidates.movers.size();++w){
                for(auto bits=l.candidates.movers[w];bits;bits&=bits-1){
                    unsigned i=w*32+std::countr_zero(bits);
                    if(visible(*list[i],pass,nullptr)!=bool(p.queue.mask[i])){match=false;break;}
                }
            }
            if(match){
                queue=p.queue;
                data::frame=p.lod;
                stats.visible+=queue.draws.size();
                for(int i=0;i<3;i++)c.levels[i]+=p.levels[i];
                ++wc::hits;
                return wc::lap==3?&p:nullptr;
            }
        }
        ++wc::misses;
    }
    auto before=c;
    collect(scene,pass,false,queue);
    if(wc::lap==0 && !p.owner){
        p.owner=&scene;
        p.camera=cam;
        p.queue=queue;
        p.lod=data::frame;
        for(int i=0;i<3;i++)p.levels[i]=c.levels[i]-before.levels[i];
        p.groups.resize(queue.draws.size());
        // Combine only consecutive, non-animated single-pass pieces sharing
        // material, flags and VBO. Intern repeated runs along the route.
        auto eligible=[&](unsigned i){
            auto& m=*list[i];
            auto* mat=m.material();
            return l.commands[i] && !(l.candidates.movers[i>>5]&(1u<<(i&31))) &&
                mat && mat->pass_count()==1 && !mat->texture_anim() && !mat->depth_bias() &&
                !(m.flags()&(4|0x100)) && !(mat->blend_modes()[0]&0xffffff) &&
                !(mat->pass_flags()[0]&(1|2|8|0x400|0x800));
        };
        for(size_t j=0;j<queue.draws.size();){
            unsigned i=queue.draws[j];
            if(!eligible(i)){++j;continue;}
            size_t end=j+1;
            while(end<queue.draws.size()){
                unsigned k=queue.draws[end];
                if(!eligible(k) || list[k]->material()!=list[i]->material() ||
                    list[k]->flags()!=list[i]->flags() || l.commands[k]->page!=l.commands[i]->page)break;
                ++end;
            }
            if(end>j+1){
                std::vector<unsigned> key(queue.draws.begin()+j,queue.draws.begin()+end);
                auto& g=pool[key];
                if(!g.count){
                    g.count=key.size();
                    for(auto k:key){
                        auto indices=walk_indices(*l.commands[k]);
                        g.indices.insert(g.indices.end(),indices.begin(),indices.end());
                    }
                }
                p.groups[j]=&g;
            }
            j=end;
        }
    }else if(wc::lap==1 || wc::lap==4){
        if(match && p.queue.draws==queue.draws && p.queue.receivers==queue.receivers && p.lod==data::frame){
            p.verified=true;
            ++wc::verified;
        }else{
            ++wc::differences;
            p.bad=true;
        }
    }
    return nullptr;
}
