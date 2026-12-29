#ifndef AMETHYST__STYLE_H
#define AMETHYST__STYLE_H

#include "components/common.h"
#include "components/properties.h"
#include "modules/color.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <list>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace Amethyst {

enum class StyleProperty {
    BACKGROUND_COLOR,
    BACKGROUND_TRANSPARENCY,
    BORDER_COLOR,
    BORDER_TRANSPARENCY,
    BORDER_PIXEL_SIZE,
    BORDER_MODE,
    CORNER_RADIUS,
    BACKGROUND_REPEAT,
    BACKGROUND_SIZE,
    BACKGROUND_STEP,
    BACKGROUND_POSITION,
    THICKNESS_SCALING,

    PADDING_TOP,
    PADDING_RIGHT,
    PADDING_BOTTOM,
    PADDING_LEFT,

    FONT_FAMILY,
    FONT_SIZE,
    TEXT_COLOR,
    TEXT_X_ALIGNMENT,
    TEXT_Y_ALIGNMENT,
    TEXT_TRUNCATE,
    TEXT_UNDERLINE,
    LINE_HEIGHT,
    STROKE_THICKNESS,
    STROKE_COLOR,

    SCROLLBAR_COLOR,
    SCROLLBAR_TRANSPARENCY,
    SCROLLBAR_THICKNESS,
    SCROLLBAR_THUMB_COLOR,
    SCROLLBAR_THUMB_TRANSPARENCY,

    ROW_HEIGHT,
    CELL_PADDING_TOP,
    CELL_PADDING_RIGHT,
    CELL_PADDING_BOTTOM,
    CELL_PADDING_LEFT,
    SEPARATOR_WIDTH,
    SEPARATOR_COLOR,

    ROW_BACKGROUND_COLOR,
    ROW_ALTERNATE_COLOR,
    ROW_HOVER_COLOR,
    ROW_SELECTED_COLOR,
    INDENT_PER_LEVEL,
    DISCLOSURE_TRIANGLE_SIZE,
    DISCLOSURE_TRIANGLE_PADDING,
    DISCLOSURE_TRIANGLE_COLOR,

    THUMB_COLOR,
    THUMB_TRANSPARENCY,
    THUMB_CORNER_RADIUS,
    THUMB_WIDTH,
    THUMB_HEIGHT,
    TRACK_HEIGHT,
    SLIDER_FILL_COLOR,
    SLIDER_LABEL_PADDING,

    CHECK_COLOR,
    CHECK_TRANSPARENCY,
    CHECKBOX_SIZE,

    HIGHLIGHT_COLOR,
    HIGHLIGHT_TRANSPARENCY,

    TAB_WIDTH,
    TAB_SPACING,
    TAB_OFFSET,
    BAR_THICKNESS,
    TAB_CORNER_RADIUS,

    HEADER_COLOR,
    HEADER_HEIGHT,

    INDICATOR_SIZE,
    INDICATOR_PADDING,
    INDICATOR_COLOR,

    IMAGE_COLOR,
    IMAGE_TRANSPARENCY,
    IMAGE_SCALE_TYPE,
    IMAGE_TILE_SIZE,
    IMAGE_SAMPLING_MODE,
    PLACEHOLDER_COLOR,
    SELECTION_COLOR,
    CURSOR_COLOR,
    CURSOR_BLINK_RATE,

    ENTRY_PADDING_X,
    ENTRY_PADDING_Y,
    ENTRY_FONT_SIZE,

    CURVE_THICKNESS,
    CURVE_COLOR,
    CURVE_KNOT_SIZE,

    MENU_ITEM_HOVER_BACKGROUND,
    MENU_SEPARATOR_COLOR,

    DROPDOWN_ITEM_FONT_SIZE,
    DROPDOWN_POPUP_BACKGROUND,
    DROPDOWN_ITEM_TEXT_COLOR,
    DROPDOWN_ITEM_DISABLED_COLOR,

    COUNT,
};

enum class ComponentType {
    UI_OBJECT,
    UI_BUTTON,
    UI_LABEL,

    FRAME,
    SCROLLING_FRAME,
    TABLE,
    TREE_VIEW,
    TEXT_BUTTON,
    IMAGE_BUTTON,
    TEXT_LABEL,
    IMAGE_LABEL,
    CANVAS,
    CHECKBOX,
    DROPDOWN,
    TAB_BAR,
    SLIDER,
    RADIO_BUTTON,
    COLLAPSIBLE_HEADER,
    TEXT_INPUT,
    TEXT_AREA,
    DRAG,
    MENU_BAR,
    SPLINE,
    CONTEXT_MENU,
    SHAPE,
};

/**
 * @brief Named sub-part of a compositing component (e.g. a TabBar's tab label, a MenuBar's entry),
 * targetable in a theme via `type#part` or `.class#part`. NONE means "not a part".
 */
enum class ComponentPart {
    NONE,
    TAB,
    ENTRY,
    HEADER,
    INDICATOR,
    ACTION,
    TOGGLE,
    RADIO,
    SEPARATOR,
    SUBMENU,
    NUMBER,
    CLOSE,
};

/**
 * @brief Class-name hash (FNV-1a 32-bit).
 */
using StyleKey = uint32_t;

/**
 * @brief The owner a part belongs to when the binding site does not say, used to match `type#part`.
 * HEADER is shared by several components, so its binders pass the owner explicitly.
 * @param part Part to look up
 * @return The usual owning component type, UI_OBJECT when there is no single owner
 */
ComponentType defaultPartOwner(ComponentPart part);

/**
 * @brief How a node takes part in part rules: which part it is, which component type owns it
 * (`tab-bar` in `tab-bar#tab`), and the classes it inherited from that owner. Inherited classes only
 * ever match rules naming a part (`.abc#tab`), so a class on a TabBar does not restyle its tabs as
 * if they carried the class themselves.
 */
struct StylePart {
    ComponentPart part = ComponentPart::NONE;
    ComponentType owner = ComponentType::UI_OBJECT;
    std::vector<StyleKey> inheritedClasses;

    StylePart() = default;
    StylePart(ComponentPart _part) : part(_part), owner(defaultPartOwner(_part)) {}
    StylePart(ComponentPart _part, ComponentType _owner) : part(_part), owner(_owner) {}

    bool operator==(const StylePart &) const = default;
};

/**
 * @brief The parts of a parsed simple selector, `type? .class? #part? :pseudo?`. Parser-facing.
 */
struct StyleSelector {
    std::optional<ComponentType> type;
    std::optional<StyleKey> cls;
    ComponentPart part = ComponentPart::NONE;
    uint16_t state = GUI_STATE_NONE;
};

/**
 * @brief Interned font-family handle; an index into the Style font-name table.
 */
struct FontHandle {
    uint32_t id = 0;
    bool operator==(const FontHandle &) const = default;
};

using StyleValue =
    std::variant<Color3, Color4, float, uvec4, vec2, UDim, BorderMode, TextXAlignment, TextYAlignment, TextTruncate, FontHandle,
                 ImageScaleType, BackgroundRepeat, ThicknessScaling, ImageSamplingMode, bool>;

inline constexpr size_t NUM_STYLE_PROPS = static_cast<size_t>(StyleProperty::COUNT);

/**
 * @brief Fully-populated resolved set: one value per property, indexed by StyleProperty.
 */
using DenseSet = std::array<StyleValue, NUM_STYLE_PROPS>;

/**
 * @brief Sparse authored set: only the properties a scope defines.
 */
using SparseSet = std::vector<std::pair<StyleProperty, StyleValue>>;

/**
 * @brief Theme store and resolver. Components query their style via the per-struct getters.
 */
class Style {
  public:
    Style();

    /**
     * @brief Access the global theme instance consulted by every component.
     * @return Reference to the singleton, replaced wholesale by load()
     */
    static Style &instance();

    /**
     * @brief Parse a theme file and replace the global instance on success.
     * @param path Filesystem path to the theme file
     * @return True if the file parsed and was installed, false on parse failure
     */
    static bool load(const std::filesystem::path &path);

    /**
     * @brief Parse a theme from source text and replace the global instance on success.
     * @param source Theme source in the .ams syntax
     * @return True if the source parsed and was installed
     */
    static bool loadFromString(const std::string &source);

    /**
     * @brief Replace the global instance with an already built theme and bump the generation.
     * @param style Theme to install
     */
    static void install(Style &&style);

    /**
     * @brief Counter bumped every time a theme is installed. Nodes compare it on arrange to know
     * their resolved style is stale, so a reload restyles widgets that already exist.
     * @return The current theme generation
     */
    static uint64_t generation();

    /**
     * @brief Resolve the base surface style for a component type, class set, pseudo-state and part.
     *
     * Starts from the baked type cascade, then layers every matching class/type-class/part/
     * class-part rule (qualified further by any active bit in `state`) in CSS-style specificity
     * order; the result is a concrete value for every themeable field. Instance overrides are
     * applied by the caller on top. Resolved sets are cached per resolved shape.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved base style
     */
    BaseStyleProperties getBaseStyle(ComponentType type, std::span<const StyleKey> classes = {}, uint16_t state = GUI_STATE_NONE,
                                     const StylePart &part = {});

    /**
     * @brief Resolve the text style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved text style, with fontFamily decoded from its handle
     */
    /**
     * @brief Resolve the theme padding (padding / padding-top ...) for a node.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Resolved padding, zero on every side unless a theme rule sets it
     */
    UDim4 getPadding(ComponentType type, std::span<const StyleKey> classes = {}, uint16_t state = GUI_STATE_NONE,
                     const StylePart &part = {});

    TextStyleProperties getTextStyle(ComponentType type, std::span<const StyleKey> classes = {}, uint16_t state = GUI_STATE_NONE,
                                     const StylePart &part = {});

    /**
     * @brief Resolve the scrolling-frame style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved scrolling-frame style
     */
    ScrollingFrameStyleProperties getScrollingFrameStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                                         uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the slider style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved slider style
     */
    SliderStyleProperties getSliderStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                         uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the drag-widget style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved drag style
     */
    DragStyleProperties getDragStyle(ComponentType type, std::span<const StyleKey> classes = {}, uint16_t state = GUI_STATE_NONE,
                                     const StylePart &part = {});

    /**
     * @brief Resolve the tab-bar style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved tab-bar style
     */
    TabBarStyleProperties getTabBarStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                         uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the table style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved table style
     */
    TableStyleProperties getTableStyle(ComponentType type, std::span<const StyleKey> classes = {}, uint16_t state = GUI_STATE_NONE,
                                       const StylePart &part = {});

    /**
     * @brief Resolve the tree-view style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved tree-view style
     */
    TreeViewStyleProperties getTreeViewStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                             uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the checkbox style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved checkbox style
     */
    CheckboxStyleProperties getCheckboxStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                             uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the collapsible-header style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved collapsible-header style
     */
    CollapsibleHeaderStyleProperties getCollapsibleHeaderStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                                               uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the text-input style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved text-input style, with the text sub-style populated
     */
    TextInputStyleProperties getTextInputStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                               uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the text-area style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved text-area style, with the text sub-style populated
     */
    TextAreaStyleProperties getTextAreaStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                             uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the image tint style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved image style
     */
    ImageStyleProperties getImageStyle(ComponentType type, std::span<const StyleKey> classes = {}, uint16_t state = GUI_STATE_NONE,
                                       const StylePart &part = {});

    /**
     * @brief Resolve the menu-bar style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved menu-bar style
     */
    MenuBarStyleProperties getMenuBarStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                           uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the spline style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved spline style
     */
    SplineStyleProperties getSplineStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                         uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the context-menu style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved context-menu style
     */
    ContextMenuStyleProperties getContextMenuStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                                   uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Resolve the dropdown style for a component type, class set, pseudo-state and part.
     * @param type Component type whose inheritance chain is walked
     * @param classes Class hashes carried by the node, in any order
     * @param state Currently active GuiState bits (GUI_STATE_NONE if idle)
     * @param part The node's sub-part, its owner type and the classes it inherits from that owner
     * @return Fully-resolved dropdown style
     */
    DropdownStyleProperties getDropdownStyle(ComponentType type, std::span<const StyleKey> classes = {},
                                             uint16_t state = GUI_STATE_NONE, const StylePart &part = {});

    /**
     * @brief Hash a class name to its token. Stateless; safe without a loaded theme.
     * @param name Class name to hash
     * @return FNV-1a 32-bit hash of the name
     */
    static StyleKey classToken(std::string_view name);

    /**
     * @brief Record a class-name string for diagnostics. Asserts on a hash collision.
     * @param token The token produced by classToken(name)
     * @param name The class name the token was derived from
     */
    void registerClassName(StyleKey token, std::string_view name);

    /**
     * @brief Intern a font-family name to a stable handle.
     * @param name Font-family name; the empty/"default" name maps to id 0
     * @return Index into the font-name table
     */
    uint32_t internFont(std::string_view name);

    /**
     * @brief Resolve a font handle back to its family name.
     * @param handle Handle returned by internFont; out-of-range falls back to the default
     * @return The interned family name
     */
    const std::string &fontName(FontHandle handle) const;

    /**
     * @brief Add a property value to a component-type scope. Parser-facing.
     * @param type Component type the rule targets
     * @param prop Property being set
     * @param value Parsed value
     */
    void addTypeValue(ComponentType type, StyleProperty prop, const StyleValue &value);

    /**
     * @brief Add a property value to a rule with any selector shape. Parser-facing.
     *
     * A bare type selector (no class, part or state) forwards to addTypeValue(). Repeated
     * selectors keep one rule per source block, so a later block wins over an earlier one at
     * equal specificity even when an unrelated rule sits between them.
     * @param selector Selector the rule targets; `type` names the owner type when `part` is set
     * @param order Theme source order of the rule's block, used to break ties
     * @param prop Property being set
     * @param value Parsed value
     */
    void addRule(const StyleSelector &selector, uint32_t order, StyleProperty prop, const StyleValue &value);

    /**
     * @brief Get the theme section-name to part map, for `#part` selector segments.
     * @return Map from part name string to ComponentPart
     */
    static const std::unordered_map<std::string, ComponentPart> &getPartNames();

    /**
     * @brief Drop the baked type sets and merge cache after the theme is mutated.
     */
    void clearResolved();

    /**
     * @brief Get the type inheritance chain for a component.
     * @param type Component type to expand
     * @return Span of the chain ordered specific to general
     */
    static std::span<const ComponentType> getTypeHierarchy(ComponentType type);

    /**
     * @brief Get the theme section-name to component-type map.
     * @return Map from section header string to component type
     */
    static const std::unordered_map<std::string, ComponentType> &getComponentTypeNames();

  private:
    const DenseSet &bakedFor(ComponentType type);
    const DenseSet &resolveSet(ComponentType type, std::span<const StyleKey> classes, uint16_t state, const StylePart &part);
    void buildDefaults();

    /**
     * @brief Declarations authored by a single rule block, plus its source order for tie-breaking.
     */
    struct Rule {
        SparseSet decls;
        uint32_t order = 0;
    };

    /**
     * @brief Lookup key for every non-baked rule. `type` is -1 when the selector names no type.
     */
    struct RuleKey {
        int32_t type = -1;
        ComponentPart part = ComponentPart::NONE;
        uint16_t state = GUI_STATE_NONE;
        bool hasClass = false;
        StyleKey cls = 0;
        bool operator==(const RuleKey &) const = default;
    };
    struct RuleKeyHash {
        size_t operator()(const RuleKey &k) const;
    };

    struct CacheKey {
        ComponentType type;
        std::vector<StyleKey> classes; // sorted
        uint16_t state = GUI_STATE_NONE;
        ComponentPart part = ComponentPart::NONE;
        ComponentType owner = ComponentType::UI_OBJECT;
        std::vector<StyleKey> inherited; // sorted
        bool operator==(const CacheKey &) const = default;
    };
    struct CacheKeyHash {
        size_t operator()(const CacheKey &k) const;
    };

    DenseSet m_defaults;
    std::unordered_map<ComponentType, SparseSet> m_rawType;
    std::unordered_map<ComponentType, DenseSet> m_typeBaked; // lazily baked

    // .class, type.class, type:pseudo, #part, type#part, .class#part, type.class#part (each optionally :pseudo)
    std::unordered_map<RuleKey, std::vector<Rule>, RuleKeyHash> m_rules;
    bool m_hasTypeStateRules = false;

    std::vector<std::string> m_fontNames;
    std::unordered_map<std::string, uint32_t> m_fontIndex;
    std::unordered_map<StyleKey, std::string> m_classNames;

    static constexpr size_t CACHE_CAP = 256;
    std::list<std::pair<CacheKey, DenseSet>> m_lru;
    std::unordered_map<CacheKey, std::list<std::pair<CacheKey, DenseSet>>::iterator, CacheKeyHash> m_cacheIndex;
};

} // namespace Amethyst

#endif // AMETHYST__STYLE_H
