#pragma once

#include <string>

BEGIN_SE()

struct VersionNumber
{
    inline VersionNumber()
        : Major(0), Minor(0), Revision(0), Build(0)
    {}

    inline VersionNumber(int32_t major, int32_t minor, int32_t revision, int32_t build)
        : Major(major), Minor(minor), Revision(revision), Build(build)
    {}

    inline std::string ToString() const
    {
        char ver[100];
        sprintf_s(ver, "%d.%d.%d.%d", Major, Minor, Revision, Build);
        return ver;
    }

    int32_t Major, Minor, Revision, Build;
};

END_SE()
