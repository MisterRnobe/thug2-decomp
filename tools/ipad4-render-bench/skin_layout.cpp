// Feed identical model weights and test matrices to both layouts using the
// actual NEON kernel. The compact stream replaces, rather than augments,
// the bind pose for the byte estimates. Both copies live in the benchmark.
#include "formats/scene_format.h"
#include "render_mobile/skin_neon.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <stdexcept>
namespace sf = scene_format;
using namespace render::mobile;
using Matrix = std::array<float, 16>;

template<unsigned UV>
struct Compact {
    float position[3];
    uint32_t bgra;
    float uv[UV];
    uint8_t bones[4];
    float weights[3];
};
static_assert(sizeof(Compact<2>) == 40 && sizeof(Compact<8>) == 64);

template<class T> T read(const uint8_t* src)
{
    T value;
    std::memcpy(&value, src, sizeof value);
    return value;
}

struct Mesh {
    unsigned influences = 1;
    bool layered = false;
    std::vector<uint8_t> original, packed;
    size_t size() const { return original.size()/sizeof(SkinSource); }

    template<unsigned N> void add(const SkinSource& v)
    {
        Compact<N> compact;
        std::memcpy(compact.position,v.position,sizeof compact.position);
        compact.bgra = v.bgra;
        std::memcpy(compact.uv,v.uv,sizeof compact.uv);
        std::memcpy(compact.bones,v.bones,sizeof compact.bones);
        std::memcpy(compact.weights,v.weights,sizeof compact.weights);
        auto offset = packed.size();
        packed.resize(offset + sizeof compact);
        std::memcpy(packed.data()+offset,&compact,sizeof compact);
    }
    Mesh(const sf::MeshBody& body, unsigned passes) : layered(passes > 1)
    {
        if (!passes || passes > 4 || !sf::vertices_fit(body,32 + passes*8))
            throw std::runtime_error("invalid skin");
        original.resize(size_t(body.vertex_count)*sizeof(SkinSource));
        // Same offsets and weight scaling as MeshRef::set_up_skinning.
        for (unsigned i=0; i<body.vertex_count; ++i) {
            const auto* src = body.vertices.data() + i*body.stride;
            SkinSource v{};
            std::memcpy(v.position,src,12);
            v.bgra = read<uint32_t>(src+28);
            std::memcpy(v.uv,src+32,passes*8);
            for (unsigned j=0; j<4; ++j) v.bones[j] = uint8_t(read<int16_t>(src+16+2*j)/3);
            auto bits = read<uint32_t>(src+12);
            for (unsigned j=0; j<3; ++j) {
                int sign = j==2 ? 512 : 1024;
                int value = int(bits & (2*sign-1));
                if (value >= sign) value -= 2*sign;
                v.weights[j] = float(double(value) * (j==2 ? 0.0019569471F : 0.0009775171F));
                if (v.weights[j]) influences = std::max(influences,j+1);
                bits >>= 11;
            }
            std::memcpy(original.data()+i*sizeof v,&v,sizeof v);
            if (layered) add<8>(v); else add<2>(v);
        }
    }
};

static unsigned skipped{};
static void load(const char* file, std::vector<Mesh>& meshes)
{
    std::ifstream input(file,std::ios::binary);
    if (!input) throw std::runtime_error(file);
    std::vector<char> bytes(std::istreambuf_iterator<char>{input},{});
    sf::MemoryStream in(bytes.data(),bytes.size());
    in.skip(sf::kHeaderSize);
    std::unordered_map<unsigned,unsigned> passes;
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Material m{};
        if (!sf::read_material(in,&m)) throw std::runtime_error(file);
        passes[m.checksum] = m.pass_count;
    }
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Sector sector{};
        if (!sf::read_sector(in,&sector)) throw std::runtime_error(file);
        for (unsigned j=0; j<sector.mesh_count; ++j) {
            sf::SectorMesh h{};
            sf::MeshBody b;
            if (!sf::read_sector_mesh(in,&h) || !sf::read_mesh_body(in,&b)) throw std::runtime_error(file);
            // The six PC vertex shader slots are zero on GLES.
            const auto sets = passes.find(h.material);
            if (b.vertex_types[0] > 6 || !b.vertex_count || b.has_vertex_bytes || sets == passes.end() ||
                !sets->second || sets->second > 4 || !sf::vertices_fit(b,32+8*sets->second)) {
                ++skipped;
                continue;
            }
            meshes.emplace_back(b,sets->second);
        }
    }
    if (!in.ok()) throw std::runtime_error(file);
}

template<bool packed, class Output, unsigned N>
static void transform(const Mesh& mesh, std::span<Matrix> bones, std::vector<Output>& out)
{
    using Source = std::conditional_t<packed, Compact<N>, SkinSource>;
    out.resize(mesh.size());
    if (!skin_neon<Matrix,Output,Source>(packed ? mesh.packed : mesh.original, mesh.influences, bones, std::span(out)))
        throw std::runtime_error("invalid palette");
}
template<class Output, unsigned N>
static void check(const Mesh& mesh, std::span<Matrix> bones)
{
    std::vector<Output> a,b;
    transform<false,Output,N>(mesh,bones,a);
    transform<true,Output,N>(mesh,bones,b);
    if (std::memcmp(a.data(),b.data(),a.size()*sizeof(Output))) throw std::runtime_error("different vertices");
}

template<bool packed>
static double timed(std::span<const Mesh> meshes, std::span<Matrix> bones, int repeats)
{
    std::vector<Vertex> single;
    std::vector<LayerVertex> layered;
    single.reserve(65535);
    layered.reserve(65535);
    auto start = std::chrono::steady_clock::now();
    for (int i=0; i<repeats; ++i) {
        for (const auto& mesh : meshes) {
            if (mesh.layered) transform<packed,LayerVertex,8>(mesh,bones,layered);
            else transform<packed,Vertex,2>(mesh,bones,single);
        }
    }
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/repeats;
}

static void bench(std::span<const Mesh> meshes)
{
    size_t vertices=0, bytes=0, single=0;
    for (const auto& m : meshes) {
        vertices += m.size();
        bytes += m.packed.size();
        if (!m.layered) single += m.size();
    }
    if (!vertices) throw std::runtime_error("no skinned vertices");
    std::array<Matrix,256> bones;
    for (unsigned i=0; i<bones.size(); ++i)
        bones[i] = {0.8f,0.6f,0,0,-0.6f,0.8f,0,0,0,0,1,0,float(i),float(i)*.1f,0,1};
    for (const auto& mesh : meshes) {
        if (mesh.layered) check<LayerVertex,8>(mesh,bones);
        else check<Vertex,2>(mesh,bones);
    }
    int repeats = std::max(1,int(250000/vertices));
    std::vector<double> a,b;
    unsigned wins=0;
    for (unsigned i=0; i<24; ++i) {
        double base, compact;
        if (i%2) { base=timed<false>(meshes,bones,repeats); compact=timed<true>(meshes,bones,repeats); }
        else { compact=timed<true>(meshes,bones,repeats); base=timed<false>(meshes,bones,repeats); }
        if (i>=2) { a.push_back(base); b.push_back(compact); wins+=compact<base; }
    }
    std::sort(a.begin(),a.end()); std::sort(b.begin(),b.end());
    std::printf("meshes=%zu vertices=%zu single=%zu original=%zu compact=%zu ms=%.4f->%.4f wins=%u/%zu\n",
                meshes.size(),vertices,single,vertices*sizeof(SkinSource),bytes,(a[10]+a[11])/2,(b[10]+b[11])/2,wins,a.size());
}

int main(int argc, char** argv)
{
    try {
        std::vector<Mesh> meshes;
        for (int i=1; i<argc; ++i) load(argv[i],meshes);
        std::printf("files=%d skipped_meshes=%u\n",argc-1,skipped);
        bench(meshes);
        size_t active=0, n=0;
        while (n<meshes.size() && active<10000) active+=meshes[n++].size();
        if (n<meshes.size()) bench(std::span(meshes).first(n));
    } catch (const std::exception& e) { std::fprintf(stderr,"%s\n",e.what()); return 1; }
}
