using System;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Avalonia.Controls;
using Avalonia.Dialogs;
using Avalonia.Dialogs.Internal;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using Forge.App.Views;
using Xunit;

namespace Forge.App.Tests;

public class FileDialogTests {
    static ManagedFileChooserItemViewModel Place(string path, ManagedFileChooserItemType type = ManagedFileChooserItemType.Volume) => new() { Path = path, DisplayName = "disk", ItemType = type };

    /// <summary>The dialog that is open now, with the keyboard in it. Escape closes it.</summary>
    internal static ManagedFileChooser Shown(MainWindow window) {
        for (int i = 0; i < 200; i++) {
            Setup.Settle();
            if (window.GetVisualDescendants().OfType<ManagedFileChooser>().FirstOrDefault() is { IsKeyboardFocusWithin: true } chooser) return chooser;
            System.Threading.Thread.Sleep(20);
        }
        throw new InvalidOperationException("No file dialog has the keyboard.");
    }

    /// <summary>Types a whole path in the dialog for a new file, with keys only.</summary>
    internal static void SaveAs(MainWindow window, string path) {
        var name = Shown(window).GetVisualDescendants().OfType<TextBox>().First(b => b.IsEffectivelyVisible && b.DataContext is ManagedFileChooserViewModel && b.Name != "Location" && b.Text?.EndsWith(Path.GetExtension(path)) == true);
        Assert.True(name.IsFocused, "Enter alone saves under the suggested name");
        name.SelectAll();
        window.KeyTextInput(path);
        Hands.Press(window, PhysicalKey.Enter);
        for (int i = 0; i < 100 && window.GetVisualDescendants().OfType<ManagedFileChooser>().Any(); i++) { System.Threading.Thread.Sleep(20); Setup.Settle(); }
        Assert.Empty(window.OwnedWindows);
        Assert.Empty(window.GetVisualDescendants().OfType<ManagedFileChooser>());
    }

    internal static void Close(MainWindow window) {
        Shown(window);
        Hands.Press(window, PhysicalKey.Escape);
        Assert.Empty(window.GetVisualDescendants().OfType<ManagedFileChooser>());
    }

    [Fact]
    public void Each_disk_is_listed_once() {
        var places = new[] {
            Place("/home/player", ManagedFileChooserItemType.Folder), Place("/"), Place("/etc"), Place("/sysroot/ostree/deploy/default/var"), Place("/var/home"), Place("/boot/efi"), Place("/dev/shm"), Place("/proc"), Place("/sys/fs/cgroup"), Place("/run/user/1000"),
            Place("/run/media/player/Card"), Place("/run/media/player/Card"), Place("/games"), Place("/variety")
        };
        Assert.Equal(["/home/player", "/", "/run/media/player/Card", "/games", "/variety"], places.Except(FileDialogRoot.Extra(places)).Select(p => p.Path));
    }

    [AvaloniaFact(Timeout = 20000)]
    public async Task The_file_dialog_opens_in_the_window_has_the_keyboard_and_gives_the_files_to_the_core() {
        string folder = Directory.CreateTempSubdirectory("forge-app-test").FullName;
        string before = Directory.GetCurrentDirectory();
        try {
            Directory.CreateDirectory(Path.Combine(folder, "Inside"));
            await File.WriteAllTextAsync(Path.Combine(folder, "Inside", "Demo Mod.asi"), "made up", TestContext.Current.CancellationToken);
            Directory.SetCurrentDirectory(folder);  // the dialog starts here
            var (window, forge) = Setup.Open(1280);
            string? Got() => forge.Screens.Import?.Lines.FirstOrDefault(l => l.Contains("Demo Mod.asi"));
            window.Named<Button>("Install").Focus();
            Hands.Press(window, PhysicalKey.Enter);
            ManagedFileChooser? chooser = null;
            for (int i = 0; i < 200 && chooser?.IsKeyboardFocusWithin != true; i++) {
                await Task.Delay(20, TestContext.Current.CancellationToken);
                Setup.Settle();
                chooser = window.GetVisualDescendants().OfType<ManagedFileChooser>().FirstOrDefault();
            }
            Assert.Empty(window.OwnedWindows);
            string? Here() => ((window.FocusManager!.GetFocusedElement() as Control)?.DataContext as ManagedFileChooserItemViewModel)?.DisplayName;
            Assert.True(chooser?.IsKeyboardFocusWithin, "the dialog has the keyboard");
            Assert.Equal("Inside", Here());
            Hands.Press(window, PhysicalKey.Enter);
            Assert.Equal("Demo Mod.asi", Here());
            Hands.Press(window, PhysicalKey.Enter);
            for (int i = 0; i < 100 && Got() == null; i++) { await Task.Delay(20, TestContext.Current.CancellationToken); Setup.Settle(); }
            Assert.NotNull(Got());
            Assert.NotEmpty(Directory.GetFiles(forge.Game.Folder, "Demo Mod.asi*"));
            Assert.True(window.Named<Button>("Install").IsFocused);

            forge.Screens.ShowImport(null);
            Hands.Press(window, PhysicalKey.Enter);
            Assert.NotEmpty(window.GetVisualDescendants().OfType<ManagedFileChooser>());
            Hands.Press(window, PhysicalKey.Escape);
            Assert.Empty(window.GetVisualDescendants().OfType<ManagedFileChooser>());
            Assert.Null(forge.Screens.Import);
            window.Close();
        } finally {
            Directory.SetCurrentDirectory(before);
            Directory.Delete(folder, true);
        }
    }

    [AvaloniaFact]
    public void Names_in_capitals_are_listed_too() {
        string folder = Directory.CreateDirectory(Path.Combine(Isolation.Home, "capitals-" + Guid.NewGuid().ToString("N"))).FullName;
        string before = Directory.GetCurrentDirectory();
        string[] mods = ["ONE.ZIP", "TWO.ASI", "THREE.DLL", "Four.Zip", "five.zip", "SIX.7Z", "SEVEN.RAR"];
        try {
            foreach (string name in mods.Append("not-one.mp4")) File.WriteAllText(Path.Combine(folder, name), "made up");
            Directory.SetCurrentDirectory(folder);  // the dialog starts here
            var (window, _) = Setup.Open(1280);
            Hands.Click(window, window.Named<Button>("Install"));
            var model = (ManagedFileChooserViewModel)Shown(window).DataContext!;
            Assert.Equal(mods.Order(StringComparer.Ordinal), model.Items.Select(i => i.DisplayName!).Order(StringComparer.Ordinal));
            Close(window);
            window.Close();
        } finally {
            Directory.SetCurrentDirectory(before);
            Directory.Delete(folder, true);
        }
    }
}
