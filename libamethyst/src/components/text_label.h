/*
 * Text display label
 */

#ifndef AMETHYST__TEXT_LABEL_H
#define AMETHYST__TEXT_LABEL_H

#include "components/instance.h"
#include "components/properties.h"
#include "components/ui_label.h"
#include "modules/glyph_buffer.h"
#include "modules/text_processor.h"
#include "modules/text_underline.h"

#include <string>

namespace Amethyst {

struct GeometryAllocation;

class TextLabel : public UILabel {
  public:
    TextLabel();
    virtual ~TextLabel();

    void draw(DrawContext &ctx) override;
    void resolveStyle() override;

    bool setTextStyleProperties(const TextStylePropertiesArgs &props);
    const TextStyleProperties &getTextStyleProperties() const { return m_textStyle; }

    void setText(std::string text);
    const std::string &getText() const { return m_text; }

    vec2 getTextSize() const { return m_textSize; }

  protected:
    /**
     * @brief The larger of its text, drawn in the window it sits in, and the extent of its children
     * @return The content size in logical pixels
     */
    vec2 automaticContentSize(vec2 available) const override;

  protected:
    TextStyleProperties m_textStyle;
    std::string m_text;

  private:
    /**
     * @brief Re-shapes or repositions the text glyphs based on what changed since last draw.
     * @param ctx The draw context providing the text processor and geometry registry
     */
    void updateTextGeometry(DrawContext &ctx);

    /**
     * @brief Shifts the text quad in place (cheap path, only the origin or the draw order moved).
     * @param ctx The draw context providing the geometry registry
     * @param delta The amount to move the quad by
     * @param zIndex The z to give the text quad
     * @param visible Whether the text should be visible
     */
    void repositionGlyphs(DrawContext &ctx, vec2 delta, int32_t zIndex, bool visible);

    /**
     * @brief Lays the text out from scratch and re-uploads the glyph slice (expensive path).
     * @param ctx The draw context providing the text processor and geometry registry
     * @param effectiveFontSize The resolved font size after textScaled adjustment
     * @param zIndex The z-index to assign to the text quad
     * @param visible Whether the text should be visible
     */
    void reshapeGlyphs(DrawContext &ctx, float effectiveFontSize, int32_t zIndex, bool visible);

    /**
     * @brief Give the glyph slice back, keeping the quad, and force a re-shape next draw.
     * @param ctx The draw context providing the geometry registry
     */
    void releaseGlyphSlice(DrawContext &ctx);

    /**
     * @brief Release the text quad and its glyph slice.
     * @param ctx The draw context providing the geometry registry
     */
    void releaseText(DrawContext &ctx);

    GeometryAllocation *m_textAlloc = nullptr;
    GlyphSliceHandle m_glyphSlice;
    TextLayoutState m_textLayout;
    TextUnderline m_underline;
    vec2 m_textSize = {0.0f, 0.0f};
    FontId m_font;
};

} // namespace Amethyst

#endif // AMETHYST__TEXT_LABEL_H
