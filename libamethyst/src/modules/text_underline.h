/**
 * @file text_underline.h
 * @brief The lines drawn under a text
 */

#ifndef AMETHYST__TEXT_UNDERLINE_H
#define AMETHYST__TEXT_UNDERLINE_H

#include "math/math.h"
#include "modules/text_processor.h"
#include "rendering/geometry_registry.h"
#include "rendering/instance_data.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Amethyst {

/**
 * @brief Owns the drawn underlines of one text.
 */
class TextUnderline {
  public:
    TextUnderline() = default;
    ~TextUnderline();

    TextUnderline(const TextUnderline &) = delete;
    TextUnderline &operator=(const TextUnderline &) = delete;

    /**
     * @brief Replace the drawn underlines.
     * @param registry Registry to draw into
     * @param lines One underline per line of text, none to draw nothing
     * @param textQuad The drawn text, whose color, clip rect, z and visibility the underlines take
     * @param scale How many window pixels one layout pixel covers
     * @param offset Where the layout origin lands in the window
     */
    void set(GeometryRegistry *registry, std::span<const UnderlineRect> lines, const InstanceData &textQuad, float scale,
             vec2 offset);

    /**
     * @brief Move the drawn underlines without changing their size.
     * @param delta Distance to move by
     * @param clipRect Clip rect to give them
     * @param zIndex The z to give them
     * @param visible Whether they are visible
     */
    void move(vec2 delta, const vec4 &clipRect, int32_t zIndex, bool visible);

    /**
     * @brief Stop drawing the underlines.
     */
    void clear();

  private:
    std::vector<GeometryAllocation *> m_allocations;
};

} // namespace Amethyst

#endif // AMETHYST__TEXT_UNDERLINE_H
