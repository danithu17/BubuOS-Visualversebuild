using System.IO;
using System.Diagnostics;
using System.Windows;
using System.Windows.Input;
using System.Windows.Threading;

namespace VisualVerseOS;

public partial class MainWindow : Window
{
    private readonly DispatcherTimer _clockTimer = new() { Interval = TimeSpan.FromSeconds(1) };
    private FinderWindow? _finder;

    public MainWindow()
    {
        InitializeComponent();
        _clockTimer.Tick += (_, _) => UpdateClock();
        _clockTimer.Start();
    }

    private void Window_Loaded(object sender, RoutedEventArgs e)
    {
        Left = 0;
        Top = 0;
        Width = SystemParameters.PrimaryScreenWidth;
        Height = SystemParameters.PrimaryScreenHeight;
        UpdateClock();
        Activate();
    }

    private void UpdateClock()
    {
        var now = DateTime.Now;
        MenuClock.Text = now.ToString("ddd  d MMM  HH:mm");
        WidgetClock.Text = now.ToString("HH:mm");
        WidgetDate.Text = now.ToString("dddd, d MMMM yyyy");
        NotificationDate.Text = now.ToString("dddd, d MMMM");
    }

    private void ShowOnly(FrameworkElement panel)
    {
        SearchPanel.Visibility = Visibility.Collapsed;
        ControlCenterPanel.Visibility = Visibility.Collapsed;
        NotificationsPanel.Visibility = Visibility.Collapsed;
        LaunchpadPanel.Visibility = Visibility.Collapsed;
        panel.Visibility = Visibility.Visible;
    }

    private void HidePanels()
    {
        SearchPanel.Visibility = Visibility.Collapsed;
        ControlCenterPanel.Visibility = Visibility.Collapsed;
        NotificationsPanel.Visibility = Visibility.Collapsed;
        LaunchpadPanel.Visibility = Visibility.Collapsed;
    }

    private void OpenApp(string target)
    {
        try
        {
            Process.Start(new ProcessStartInfo(target) { UseShellExecute = true });
        }
        catch (Exception ex)
        {
            MessageBox.Show(this, $"Could not open this app.\n\n{ex.Message}",
                "VisualVerse", MessageBoxButton.OK, MessageBoxImage.Information);
        }
    }

    private void Finder_Click(object sender, RoutedEventArgs e) => OpenFinder();

    private void OpenFinder()
    {
        if (_finder is { IsVisible: true })
        {
            _finder.Activate();
            return;
        }

        _finder = new FinderWindow();
        _finder.Closed += (_, _) => _finder = null;
        _finder.Show();
        _finder.Activate();
    }

    private void Browser_Click(object sender, RoutedEventArgs e) => OpenApp("https://www.google.com");
    private void Settings_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:");
    private void Notes_Click(object sender, RoutedEventArgs e) => OpenApp("notepad.exe");
    private void Calculator_Click(object sender, RoutedEventArgs e) => OpenApp("calc.exe");
    private void Photos_Click(object sender, RoutedEventArgs e) => OpenApp("ms-photos:");
    private void Launchpad_Click(object sender, RoutedEventArgs e) => ShowOnly(LaunchpadPanel);
    private void ControlCenter_Click(object sender, RoutedEventArgs e) => ShowOnly(ControlCenterPanel);
    private void Notifications_Click(object sender, RoutedEventArgs e) => ShowOnly(NotificationsPanel);

    private void Search_Click(object sender, RoutedEventArgs e)
    {
        ShowOnly(SearchPanel);
        SearchBox.Clear();
        SearchBox.Focus();
    }

    private void SearchSubmit_Click(object sender, RoutedEventArgs e) => RunSearch();
    private void SearchBox_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter)
        {
            RunSearch();
            e.Handled = true;
        }
    }

    private void RunSearch()
    {
        var query = SearchBox.Text.Trim();
        if (string.IsNullOrWhiteSpace(query)) return;
        HidePanels();
        switch (query.ToLowerInvariant())
        {
            case "finder":
            case "files":
                OpenFinder();
                return;
            case "browser":
            case "web":
                Browser_Click(this, new RoutedEventArgs());
                return;
            case "settings":
                Settings_Click(this, new RoutedEventArgs());
                return;
            case "notes":
            case "notepad":
                Notes_Click(this, new RoutedEventArgs());
                return;
            case "calculator":
            case "calc":
                Calculator_Click(this, new RoutedEventArgs());
                return;
        }

        if (File.Exists(query) || Directory.Exists(query))
            OpenApp(query);
        else
            OpenApp("https://www.google.com/search?q=" + Uri.EscapeDataString(query));
    }

    private void NetworkSettings_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:network");
    private void BluetoothSettings_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:bluetooth");
    private void DisplaySettings_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:display");
    private void SoundSettings_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:sound");
    private void Personalization_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:personalization");
    private void NotificationSettings_Click(object sender, RoutedEventArgs e) => OpenApp("ms-settings:notifications");
    private void MissionControl_Click(object sender, RoutedEventArgs e) => ShowOnly(LaunchpadPanel);
    private void ClosePanels_Click(object sender, RoutedEventArgs e) => HidePanels();

    private void Menu_Edit_Click(object sender, RoutedEventArgs e)
    {
        MessageBox.Show(this, "Edit actions are available inside individual apps.",
            "VisualVerse", MessageBoxButton.OK, MessageBoxImage.Information);
    }

    private void Help_Click(object sender, RoutedEventArgs e)
    {
        MessageBox.Show(this,
            "VisualVerse OS is an independent macOS-inspired desktop experience for Windows.\n\n" +
            "Press Escape to close panels. Press Ctrl+Alt+Shift+Q to exit the shell.",
            "About VisualVerse", MessageBoxButton.OK, MessageBoxImage.Information);
    }

    private void Window_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Escape)
        {
            HidePanels();
            e.Handled = true;
        }
        else if (e.Key == Key.Space &&
                 Keyboard.Modifiers.HasFlag(ModifierKeys.Control) &&
                 Keyboard.Modifiers.HasFlag(ModifierKeys.Shift))
        {
            Search_Click(this, new RoutedEventArgs());
            e.Handled = true;
        }
        else if (e.Key == Key.Q &&
                 Keyboard.Modifiers.HasFlag(ModifierKeys.Control) &&
                 Keyboard.Modifiers.HasFlag(ModifierKeys.Alt) &&
                 Keyboard.Modifiers.HasFlag(ModifierKeys.Shift))
        {
            Close();
        }
    }

    protected override void OnClosed(EventArgs e)
    {
        _clockTimer.Stop();
        base.OnClosed(e);
    }
}
