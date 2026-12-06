#pragma once
#include <juce_core/juce_core.h>

// Locations of the helper programs (yt-dlp, ffmpeg) and the output folder.
namespace tools
{
    inline juce::File dataDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("YTSampler");
        d.createDirectory();
        return d;
    }

    inline juce::File binDir()
    {
        auto d = dataDir().getChildFile ("bin");
        d.createDirectory();
        return d;
    }

    inline juce::File outputDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("YTSampler");
        d.createDirectory();
        return d;
    }

    inline juce::String exeName (const juce::String& base)
    {
       #if JUCE_WINDOWS
        return base + ".exe";
       #else
        return base;
       #endif
    }

    inline const char* pathSeparator()
    {
       #if JUCE_WINDOWS
        return ";";
       #else
        return ":";
       #endif
    }

    // Our own copy first, then anything on PATH (plus common Homebrew locations on macOS,
    // because DAWs launch plugins with a very small PATH).
    inline juce::File find (const juce::String& base)
    {
        auto exe = exeName (base);
        auto local = binDir().getChildFile (exe);
        if (local.existsAsFile())
            return local;

        juce::StringArray dirs;
        dirs.addTokens (juce::SystemStats::getEnvironmentVariable ("PATH", {}), pathSeparator(), "\"");
       #if JUCE_MAC
        dirs.add ("/opt/homebrew/bin");
        dirs.add ("/usr/local/bin");
       #endif

        for (auto& d : dirs)
        {
            if (d.isEmpty() || ! juce::File::isAbsolutePath (d))
                continue;
            auto f = juce::File (d).getChildFile (exe);
            if (f.existsAsFile())
                return f;
        }
        return {};
    }
}
