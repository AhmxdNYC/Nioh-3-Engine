using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // What every page does the same way: it reads through one session, talks through one window, and says when something changed.
    // Everything is called on the window's thread, and Changed comes on it.
    public abstract class ForgePage : ViewObject {
        internal readonly ForgeSession Session;
        internal readonly IForgeHost Host;

        internal ForgePage(ForgeSession session, IForgeHost host) { Session = session; Host = host; }

        // Something on the page changed.
        public event Action Changed;

        internal void Tell() {
            RaiseChanged();
            if (Changed != null) Changed();
        }

        internal static void Play(ForgeSound sound) { ForgeAudio.Play(sound); }
        internal void Record(string kind, string text) { ActivityLog.Record(Session.Root, kind, text); }

        internal void Failed(Exception error) {
            Record("ERROR", error.GetType().Name + ": " + error.Message + (error.TargetSite != null ? " at " + error.TargetSite.DeclaringType + "." + error.TargetSite.Name : ""));
            Host.Say(error.Message, null);
        }

        internal void Try(Action action) {
            try { action(); } catch (Exception error) { Failed(error); }
        }

        // The old list when nothing in it moved, so a window does not have to build it again.
        internal static IList<T> Keep<T>(IList<T> old, List<T> now) where T : class { return old.SequenceEqual(now) ? old : now; }

        // The same for rows that are made new at every reading: `shown` is everything a row shows.
        internal static IList<T> KeepSame<T>(IList<T> old, List<T> now, Func<T, string> shown) { return old.Select(shown).SequenceEqual(now.Select(shown)) ? old : now; }

        public void Follow(ForgeLink link) {
            if (link == null) return;
            Play(ForgeSound.Tab);
            Host.Open(link);
        }
    }
}
