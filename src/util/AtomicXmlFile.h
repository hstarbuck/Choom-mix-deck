#pragma once
#include <juce_core/juce_core.h>

namespace choom
{
/** Write XML beside its destination and replace the destination only after a
    complete, flushed write. A failed write leaves the previous file untouched. */
inline bool writeXmlAtomically (const juce::XmlElement& xml, const juce::File& target)
{
    const auto parent = target.getParentDirectory();
    if (! parent.isDirectory() && ! parent.createDirectory())
        return false;

    juce::TemporaryFile temporary (target);
    {
        juce::FileOutputStream stream (temporary.getFile());
        if (! stream.openedOk())
            return false;

        xml.writeTo (stream);
        stream.flush();
        if (! stream.getStatus().wasOk())
            return false;
    }

    return temporary.overwriteTargetFileWithTemporary();
}
}
