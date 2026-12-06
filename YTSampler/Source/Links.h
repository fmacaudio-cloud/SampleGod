#pragma once
#include <juce_core/juce_core.h>

// Link classification + Spotify metadata lookup.
namespace links
{
    enum class Source { YouTube, SoundCloud, Spotify, Other, Invalid };

    inline Source classify (const juce::String& raw)
    {
        auto u = raw.trim().toLowerCase();
        if (u.startsWith ("spotify:track:"))
            return Source::Spotify;
        if (! u.startsWith ("http"))
            return Source::Invalid;
        if (u.contains ("youtube.com/") || u.contains ("youtu.be/"))
            return Source::YouTube;
        if (u.contains ("soundcloud.com/") || u.contains ("snd.sc/"))
            return Source::SoundCloud;
        if (u.contains ("open.spotify.com/"))
            return Source::Spotify;
        return Source::Other;
    }

    inline juce::String fetchString (const juce::String& url, int timeoutMs = 10000)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (timeoutMs)
                        .withNumRedirectsToFollow (5)
                        .withExtraHeaders ("User-Agent: Mozilla/5.0\r\nAccept-Language: en-US,en;q=0.9\r\n");
        if (auto in = juce::URL (url).createInputStream (opts))
            return in->readEntireStreamAsString();
        return {};
    }

    inline juce::String decodeEntities (juce::String s)
    {
        return s.replace ("&amp;", "&").replace ("&#x27;", "'").replace ("&#39;", "'")
                .replace ("&quot;", "\"").replace ("&lt;", "<").replace ("&gt;", ">");
    }

    // Reads only public metadata (title + artist) of a Spotify *track* link.
    // Returns "Artist Title" or an empty string. No audio is taken from Spotify.
    inline juce::String spotifySearchQuery (juce::String url)
    {
        url = url.trim();
        if (url.startsWith ("spotify:track:"))
            url = "https://open.spotify.com/track/" + url.fromLastOccurrenceOf (":", false, false);

        if (! url.contains ("/track/"))
            return {};

        // Strip tracking query (?si=...) for a cleaner request.
        auto clean = url.upToFirstOccurrenceOf ("?", false, false);

        auto html = fetchString (clean);
        auto title = html.fromFirstOccurrenceOf ("<title>", false, true)
                         .upToFirstOccurrenceOf ("</title>", false, true);
        title = decodeEntities (title.upToLastOccurrenceOf (" | Spotify", false, false).trim());

        // Typical: "Song Name - song and lyrics by Artist" / "Song Name - song by Artist"
        if (title.contains (" by "))
        {
            auto artist = title.fromLastOccurrenceOf (" by ", false, false).trim();
            auto song   = title.upToLastOccurrenceOf (" by ", false, false);
            if (song.contains (" - song"))
                song = song.upToLastOccurrenceOf (" - song", false, false);
            song = song.trim();
            if (artist.isNotEmpty() && song.isNotEmpty())
                return artist + " " + song;
        }

        // Fallback: oEmbed (public, no key). Usually only has the track title.
        auto json = juce::JSON::parse (fetchString ("https://open.spotify.com/oembed?url=" + juce::URL::addEscapeChars (clean, true)));
        auto t = json["title"].toString();
        return decodeEntities (t).trim();
    }
}
