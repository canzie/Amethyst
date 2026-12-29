#include "modules/text_underline.h"

namespace Amethyst {

TextUnderline::~TextUnderline()
{
    clear();
}

void TextUnderline::set(GeometryRegistry *registry, std::span<const UnderlineRect> lines, const InstanceData &textQuad,
                        float scale, vec2 offset)
{
    if (!m_allocations.empty() && (m_allocations.size() != lines.size() || m_allocations.front()->registry != registry)) {
        clear();
    }

    const bool isNew = m_allocations.empty();
    for (size_t i = 0; i < lines.size(); i++) {
        InstanceData data{};
        data.translation = lines[i].position + lines[i].size * 0.5f;
        data.scale = lines[i].size;
        data.fillColor = textQuad.fillColor;
        data.setPrimitiveType(PRIMITIVE_RECT);
        data.zIndex = textQuad.zIndex;
        data.clipRect = textQuad.clipRect;
        data.setVisible((textQuad.flags & INSTANCE_FLAG_VISIBLE) != 0);
        data.transform(scale, offset, true);

        if (isNew) {
            m_allocations.push_back(registry->submit(data));
        } else {
            registry->update(*m_allocations[i], data);
        }
    }
}

void TextUnderline::move(vec2 delta, const vec4 &clipRect, int32_t zIndex, bool visible)
{
    for (GeometryAllocation *allocation : m_allocations) {
        InstanceData *data = allocation->registry->getMutable(*allocation);
        if (data == nullptr) {
            continue;
        }
        data->translation = data->translation + delta;
        data->clipRect = clipRect;
        data->setVisible(visible);
        allocation->registry->setZIndex(*allocation, zIndex);
    }
}

void TextUnderline::clear()
{
    for (GeometryAllocation *allocation : m_allocations) {
        if (allocation->isValid()) {
            allocation->registry->release(*allocation);
        }
    }
    m_allocations.clear();
}

} // namespace Amethyst
