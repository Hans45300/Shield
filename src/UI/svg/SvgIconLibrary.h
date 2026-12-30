#pragma once
#include "SvgData.h"
#include <juce_graphics/juce_graphics.h>
#include <map>
#include <optional>

namespace shield::ui::svg {

struct SvgIcon {
    juce::Path path;
    juce::Rectangle<float> viewBox;
};

inline void collectRawPaths(const juce::Drawable& drawable,
                            juce::Path& target,
                            juce::AffineTransform transform = {}) {
    transform = drawable.getDrawableTransform().followedBy(transform);

    if (const auto* dp = dynamic_cast<const juce::DrawablePath*>(&drawable)) {
        target.addPath(dp->getPath(), transform);
    }

    if (const auto* dc = dynamic_cast<const juce::DrawableComposite*>(&drawable)) {
        for (int i = 0; i < dc->getNumChildren(); ++i) {
            collectRawPaths(dc->getChild(i), target, transform);
        }
    }
}

inline std::optional<SvgIcon> parseSvgIcon(const juce::String& text) {
    const auto drawable = juce::Drawable::createFromSVGString(text);
    if (drawable == nullptr) return std::nullopt;

    juce::Path rawPath;
    collectRawPaths(*drawable, rawPath);
    if (rawPath.isEmpty()) return std::nullopt;

    SvgIcon icon{ std::move(rawPath), drawable->getContentBoundsUntransformed() };
    return icon;
}

// Construite au premier accès, puis immuable. Thread message uniquement.
class SvgIconLibrary {
public:
    static const SvgIconLibrary& instance() {
        static const SvgIconLibrary library;
        return library;
    }
    const SvgIcon* find(const juce::String& name) const {
        const auto it = icons_.find(name);
        return it != icons_.end() ? &it->second : nullptr;
    }
    const std::map<juce::String, SvgIcon>& icons() const noexcept { return icons_; }
    const juce::StringArray& failures() const noexcept { return failures_; }

private:
    SvgIconLibrary() {
        for (int i = 0; i < SvgData::namedResourceListSize; ++i) {
            int size = 0;
            const char* data = SvgData::getNamedResource(SvgData::namedResourceList[i], size);
            const auto name = juce::String::fromUTF8(SvgData::originalFilenames[i]).upToLastOccurrenceOf(".", false, false);
            if (auto icon = parseSvgIcon(juce::String::fromUTF8(data, size)))
                icons_.emplace(name, std::move(*icon));
            else
                failures_.add(name);
        }
    }
    std::map<juce::String, SvgIcon> icons_;
    juce::StringArray failures_;
};

} // namespace shield::ui::svg