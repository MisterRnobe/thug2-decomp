#pragma once
#include <array>
#include <span>
#include <vector>
namespace render::mobile {
struct Bounds {
    std::array<float, 3> centre;
    float radius;
    bool operator==(const Bounds&) const = default;
};
class Visibility {
    struct Node {
        Bounds bounds;
        unsigned first, count, end;
    };
    std::vector<Node> nodes;
    std::vector<unsigned> order;
    unsigned finite{};
    void split(std::span<const Bounds>, unsigned, unsigned);

public:
    void build(std::span<const Bounds>);
    template<class Emit> void each_node(Emit emit) const {
        for (const auto& node : nodes) emit(node.bounds);
    }
    template<class Emit> void each_group(Emit emit) const {
        for (const auto& node : nodes)
            emit(std::span<const unsigned>(order).subspan(node.first, node.count));
    }
    // Preorder layout: a rejected node skips its whole subtree.
    template <class Test, class Emit>
    void visit(Test test, Emit emit) const
    {
        visit_indexed([&](const Bounds& b, unsigned count, unsigned) { return test(b,count); }, emit);
    }
    template<class Test, class Emit>
    void visit_indexed(Test test, Emit emit) const
    {
        for (unsigned i = 0; i < nodes.size();) {
            const auto& node = nodes[i];
            if (!test(node.bounds, node.count, i)) {
                i = node.end;
                continue;
            }
            if (node.end == i + 1)
                for (unsigned j = node.first; j < node.first + node.count; ++j)
                    emit(order[j]);
            ++i;
        }
        for (unsigned i = finite; i < order.size(); ++i)
            emit(order[i]);
    }
};
} // namespace render::mobile
