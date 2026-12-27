#define IPAD_COMPILED_MATERIAL
#include "render_mobile/gles/compiled_material.h"
#include <cassert>
struct Mesh {
    const void* key;
    auto material() const { return key; }
};
int main()
{
    namespace cm = render::mobile::compiled;
    int a{},b{};
    Mesh x{&a}, y{&b}, z{&a};
    cm::Table table;
    table.build(std::array{&x,&y,&z});
    assert(table.entries.size()==2 && table[0]==table[2] && table[1]!=table[2]);
    table[0]->tick = 20;
    {
        cm::Scope outer(table[0],&x);
        { cm::Scope nested(nullptr,&y); assert(!cm::current); }
        assert(cm::current==table[2] && cm::currentMesh==&x);
    }
    assert(!cm::current && !cm::currentMesh);
    table.build(std::array{&y,&x});
    assert(table[1]->material==&a && !table[1]->tick);
}
