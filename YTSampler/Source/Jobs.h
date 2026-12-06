#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include "Tools.h"
#include "Links.h"

// Background work (downloading, converting, installing tools). Nothing here
// ever runs on the audio thread.
namespace ytsampler
{
    struct JobState
    {
        std::atomic<float> progress { 0.0f };
        std::atomic<bool> busy { false };

        void setStatus (const juce::String& s) { const juce::ScopedLock sl (lock); status = s; }
        juce::String getStatus() const         { const juce::ScopedLock sl (lock); return status; }

        juce::Array<juce::File> getFiles() const { const juce::ScopedLock sl (lock); return files; }
        void setFiles (const juce::Array<juce::File>& f) { const juce::ScopedLock sl (lock); files = f; }
        void addFile (const juce::File& f) { const juce::ScopedLock sl (lock); files.addIfNotAlreadyThere (f); }

    private:
        mutable juce::CriticalSection lock;
        juce::String status { "Ready" };
        juce::Array<juce::File> files;
    };

    class Worker : public juce::Thread
    {
    public:
        Worker (const juce::String& name, std::function<void (Worker&)> f)
            : juce::Thread (name), fn (std::move (f)) {}

        ~Worker() override { cancel(); stopThread (8000); }

        void run() override { fn (*this); }

        void cancel()
        {
            signalThreadShouldExit();
            if (auto* p = proc.load())
                p->kill();
        }

        std::atomic<juce::ChildProcess*> proc { nullptr };

    private:
        std::function<void (Worker&)> fn;
    };

    // ---------------------------------------------------------------- download

    inline void runDownload (Worker& w, JobState& st, juce::String input, bool wav,
                             std::function<void (const juce::File&)> onFileReady)
    {
        struct Guard { JobState& s; ~Guard() { s.busy = false; } } guard { st };
        st.progress = 0.0f;

        auto ytdlp  = tools::find ("yt-dlp");
        auto ffmpeg = tools::find ("ffmpeg");

        if (! ytdlp.existsAsFile())
        {
            st.setStatus ("yt-dlp not found. Press 'Install / update tools'.");
            return;
        }
        if (! ffmpeg.existsAsFile())
        {
            st.setStatus ("ffmpeg not found. Press 'Install / update tools' (see README on Mac).");
            return;
        }

        auto source = links::classify (input);
        if (source == links::Source::Invalid)
        {
            st.setStatus ("That doesn't look like a link.");
            return;
        }

        juce::String target = input.trim();

        if (source == links::Source::Spotify)
        {
            st.setStatus ("Reading Spotify track info...");
            auto query = links::spotifySearchQuery (target);
            if (query.isEmpty())
            {
                st.setStatus ("Couldn't read that Spotify link (tracks only).");
                return;
            }
            // Spotify audio is DRM protected and is never touched. We only use the public
            // title/artist to look for the track on SoundCloud.
            target = "scsearch1:" + query;
            st.setStatus ("Searching SoundCloud for: " + query);
        }

        auto outDir = tools::outputDir();

        juce::StringArray args;
        args.add (ytdlp.getFullPathName());
        args.addArray ({ "-x", "--audio-format", wav ? "wav" : "mp3" });
        if (! wav)
            args.addArray ({ "--audio-quality", "320K" });
        args.addArray ({ "--no-playlist", "--newline", "--progress", "--no-simulate",
                         "--print", "after_move:filepath", "--restrict-filenames",
                         "-P", outDir.getFullPathName(),
                         "-o", "%(title).120B.%(ext)s",
                         "--ffmpeg-location", ffmpeg.getParentDirectory().getFullPathName(),
                         target });

        juce::ChildProcess proc;
        if (! proc.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            st.setStatus ("Could not start yt-dlp.");
            return;
        }
        w.proc = &proc;

        juce::String buffer, lastError;
        juce::File result;

        auto handleLine = [&] (const juce::String& line)
        {
            if (line.isEmpty())
                return;

            if (line.contains ("[download]") && line.contains ("%"))
            {
                auto pct = line.fromFirstOccurrenceOf ("[download]", false, false)
                               .upToFirstOccurrenceOf ("%", false, false).trim().getFloatValue();
                st.progress = juce::jlimit (0.0f, 1.0f, pct / 100.0f) * 0.9f;
                st.setStatus ("Downloading... " + juce::String (pct, 1) + "%");
            }
            else if (line.startsWith ("[ExtractAudio]") || line.startsWith ("[ffmpeg]"))
            {
                st.progress = 0.95f;
                st.setStatus ("Converting to " + juce::String (wav ? "WAV" : "MP3") + "...");
            }
            else if (line.startsWith ("ERROR"))
            {
                lastError = line;
            }
            else if (! line.startsWithChar ('[') && ! line.startsWith ("WARNING")
                     && juce::File::isAbsolutePath (line))
            {
                juce::File f (line);
                if (f.existsAsFile())
                    result = f;
            }
        };

        char chunk[2048];
        while (! w.threadShouldExit())
        {
            auto n = proc.readProcessOutput (chunk, (int) sizeof (chunk) - 1);
            if (n <= 0)
                break;

            buffer += juce::String::fromUTF8 (chunk, n);
            int idx;
            while ((idx = buffer.indexOfAnyOf ("\r\n")) >= 0)
            {
                handleLine (buffer.substring (0, idx).trim());
                buffer = buffer.substring (idx + 1);
            }
        }
        handleLine (buffer.trim());

        if (w.threadShouldExit())
        {
            proc.kill();
            w.proc = nullptr;
            st.progress = 0.0f;
            st.setStatus ("Cancelled.");
            return;
        }

        proc.waitForProcessToFinish (10000);
        auto exitCode = proc.getExitCode();
        w.proc = nullptr;

        if (exitCode == 0 && result.existsAsFile())
        {
            st.addFile (result);
            st.progress = 1.0f;
            st.setStatus ("Done: " + result.getFileName()
                          + (source == links::Source::Spotify ? "  (matched via SoundCloud, check it's the right version)" : ""));
            if (onFileReady)
                onFileReady (result);
        }
        else
        {
            st.progress = 0.0f;
            st.setStatus (lastError.isNotEmpty() ? lastError.substring (0, 160)
                                                 : "Failed (yt-dlp exit code " + juce::String (exitCode) + ").");
        }
    }

    // ------------------------------------------------------------ tool install

    inline bool downloadToFile (Worker& w, JobState& st, const juce::String& url, const juce::File& dest,
                                float p0, float p1, const juce::String& label)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (20000)
                        .withNumRedirectsToFollow (8);
        auto in = juce::URL (url).createInputStream (opts);
        if (in == nullptr)
            return false;

        auto tmp = dest.getSiblingFile (dest.getFileName() + ".part");
        tmp.deleteFile();

        {
            juce::FileOutputStream out (tmp);
            if (out.failedToOpen())
                return false;

            auto total = in->getTotalLength();
            juce::int64 got = 0;
            char buf[65536];

            while (! w.threadShouldExit())
            {
                auto n = in->read (buf, (int) sizeof (buf));
                if (n <= 0)
                    break;
                out.write (buf, (size_t) n);
                got += n;

                if (total > 0)
                    st.progress = p0 + (p1 - p0) * (float) ((double) got / (double) total);
                st.setStatus (label + " " + juce::String ((double) got / 1048576.0, 1) + " MB");
            }
            out.flush();
        }

        if (w.threadShouldExit() || ! in->isExhausted())
        {
            tmp.deleteFile();
            return false;
        }

        dest.deleteFile();
        return tmp.moveFileTo (dest);
    }

    inline void runToolUpdate (Worker& w, JobState& st)
    {
        struct Guard { JobState& s; ~Guard() { s.busy = false; } } guard { st };
        st.progress = 0.0f;

       #if JUCE_WINDOWS
        const juce::String ytUrl = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe";
       #elif JUCE_MAC
        const juce::String ytUrl = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_macos";
       #else
        const juce::String ytUrl = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_linux";
       #endif

        auto ytDest = tools::binDir().getChildFile (tools::exeName ("yt-dlp"));
        if (! downloadToFile (w, st, ytUrl, ytDest, 0.0f, 0.3f, "Downloading yt-dlp"))
        {
            st.setStatus (w.threadShouldExit() ? "Cancelled." : "Couldn't download yt-dlp (check your connection).");
            return;
        }
       #if ! JUCE_WINDOWS
        ytDest.setExecutePermission (true);
       #endif

       #if JUCE_WINDOWS
        if (! tools::binDir().getChildFile ("ffmpeg.exe").existsAsFile()
            || ! tools::binDir().getChildFile ("ffprobe.exe").existsAsFile())
        {
            auto zipFile = tools::binDir().getChildFile ("ffmpeg.zip");
            if (! downloadToFile (w, st,
                    "https://github.com/yt-dlp/FFmpeg-Builds/releases/latest/download/ffmpeg-master-latest-win64-gpl.zip",
                    zipFile, 0.3f, 0.9f, "Downloading ffmpeg"))
            {
                st.setStatus (w.threadShouldExit() ? "Cancelled." : "Couldn't download ffmpeg.");
                return;
            }

            st.setStatus ("Unpacking ffmpeg...");
            {
                juce::ZipFile zip (zipFile);
                for (int i = 0; i < zip.getNumEntries(); ++i)
                {
                    auto name = zip.getEntry (i)->filename;
                    for (auto exe : { "ffmpeg.exe", "ffprobe.exe" })
                    {
                        if (name.endsWith ("/bin/" + juce::String (exe)))
                        {
                            std::unique_ptr<juce::InputStream> s (zip.createStreamForEntry (i));
                            auto target = tools::binDir().getChildFile (exe);
                            target.deleteFile();
                            juce::FileOutputStream out (target);
                            if (s != nullptr && ! out.failedToOpen())
                                out.writeFromInputStream (*s, -1);
                        }
                    }
                }
            }
            zipFile.deleteFile();
        }
       #else
        if (! tools::find ("ffmpeg").existsAsFile())
        {
            st.setStatus ("yt-dlp installed. ffmpeg missing: run 'brew install ffmpeg' in Terminal.");
            return;
        }
       #endif

        st.progress = 1.0f;
        st.setStatus ("Tools installed / up to date.");
    }
}
