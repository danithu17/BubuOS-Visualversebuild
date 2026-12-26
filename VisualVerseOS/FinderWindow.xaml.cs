using System.Collections.ObjectModel;
using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Input;

namespace VisualVerseOS;

public sealed class FinderEntry
{
    public string Name { get; init; } = "";
    public string Kind { get; init; } = "";
    public string Modified { get; init; } = "";
    public string FullPath { get; init; } = "";
    public bool IsDirectory { get; init; }
}

public partial class FinderWindow : Window
{
    public ObservableCollection<FinderEntry> Entries { get; } = new();
    private readonly Stack<string> _back = new();
    private readonly Stack<string> _forward = new();
    private string _currentPath = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);

    public FinderWindow()
    {
        InitializeComponent();
        DataContext = this;
    }

    private void Finder_Loaded(object sender, RoutedEventArgs e) => Navigate(_currentPath, clearHistory: true);

    private void Navigate(string path, bool clearHistory = false)
    {
        try
        {
            var full = Path.GetFullPath(Environment.ExpandEnvironmentVariables(path.Trim().Trim('"')));
            if (!Directory.Exists(full)) { StatusText.Text = "Folder not found"; return; }

            if (!clearHistory && !string.Equals(full, _currentPath, StringComparison.OrdinalIgnoreCase))
            {
                _back.Push(_currentPath);
                _forward.Clear();
            }

            _currentPath = full;
            PathBox.Text = full;
            Entries.Clear();

            var directories = Directory.EnumerateDirectories(full).OrderBy(x => Path.GetFileName(x), StringComparer.OrdinalIgnoreCase);
            var files = Directory.EnumerateFiles(full).OrderBy(x => Path.GetFileName(x), StringComparer.OrdinalIgnoreCase);

            foreach (var item in directories.Concat(files))
            {
                try
                {
                    FileSystemInfo info = Directory.Exists(item) ? new DirectoryInfo(item) : new FileInfo(item);
                    Entries.Add(new FinderEntry
                    {
                        Name = info.Name,
                        Kind = info is DirectoryInfo ? "Folder" : "File",
                        Modified = info.LastWriteTime.ToString("yyyy-MM-dd HH:mm"),
                        FullPath = item,
                        IsDirectory = info is DirectoryInfo
                    });
                }
                catch (UnauthorizedAccessException) { }
                catch (IOException) { }
            }
            StatusText.Text = $"{Entries.Count} items    •    {full}";
        }
        catch (Exception ex)
        {
            StatusText.Text = "Unable to open folder";
            MessageBox.Show(this, ex.Message, "Finder", MessageBoxButton.OK, MessageBoxImage.Information);
        }
    }

    private void OpenSelected()
    {
        if (FileList.SelectedItem is not FinderEntry entry) return;
        if (entry.IsDirectory) Navigate(entry.FullPath);
        else
        {
            try { Process.Start(new ProcessStartInfo(entry.FullPath) { UseShellExecute = true }); }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Finder", MessageBoxButton.OK, MessageBoxImage.Information); }
        }
    }

    private void FileList_MouseDoubleClick(object sender, MouseButtonEventArgs e) => OpenSelected();
    private void PathBox_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter) { Navigate(PathBox.Text); e.Handled = true; }
    }

    private void Home_Click(object sender, RoutedEventArgs e) => Navigate(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile));
    private void Desktop_Click(object sender, RoutedEventArgs e) => Navigate(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory));
    private void Documents_Click(object sender, RoutedEventArgs e) => Navigate(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments));
    private void Downloads_Click(object sender, RoutedEventArgs e) => Navigate(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads"));
    private void Pictures_Click(object sender, RoutedEventArgs e) => Navigate(Environment.GetFolderPath(Environment.SpecialFolder.MyPictures));
    private void Music_Click(object sender, RoutedEventArgs e) => Navigate(Environment.GetFolderPath(Environment.SpecialFolder.MyMusic));
    private void ThisPC_Click(object sender, RoutedEventArgs e) => Navigate(Path.GetPathRoot(Environment.GetFolderPath(Environment.SpecialFolder.System)) ?? "C:\\");
    private void Back_Click(object sender, RoutedEventArgs e)
    {
        if (_back.Count == 0) return;
        _forward.Push(_currentPath);
        Navigate(_back.Pop(), clearHistory: true);
    }
    private void Forward_Click(object sender, RoutedEventArgs e)
    {
        if (_forward.Count == 0) return;
        _back.Push(_currentPath);
        Navigate(_forward.Pop(), clearHistory: true);
    }
    private void NewFolder_Click(object sender, RoutedEventArgs e)
    {
        var path = Path.Combine(_currentPath, "New Folder");
        var name = "New Folder";
        var suffix = 2;
        while (Directory.Exists(path) || File.Exists(path))
        {
            name = $"New Folder {suffix++}";
            path = Path.Combine(_currentPath, name);
        }
        try { Directory.CreateDirectory(path); Navigate(_currentPath, clearHistory: true); }
        catch (Exception ex) { MessageBox.Show(this, ex.Message, "Finder", MessageBoxButton.OK, MessageBoxImage.Warning); }
    }

    private void TitleBar_MouseLeftButtonDown(object sender, MouseButtonEventArgs e)
    {
        if (e.ButtonState == MouseButtonState.Pressed) DragMove();
    }
    private void Close_Click(object sender, RoutedEventArgs e) => Close();
    private void Minimize_Click(object sender, RoutedEventArgs e) => WindowState = WindowState.Minimized;
    private void Maximize_Click(object sender, RoutedEventArgs e) =>
        WindowState = WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;
}
