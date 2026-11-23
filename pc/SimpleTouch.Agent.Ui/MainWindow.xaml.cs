using System.ComponentModel;
using System.Windows;
using SimpleTouch.Agent.Ui.ViewModels;

namespace SimpleTouch.Agent.Ui;

/// <summary>
/// 主窗口（0.29.0 自绘标题栏外壳）：
/// · 关闭=隐藏（托盘常驻，见 App.ExitApplication 的 IsExiting 标记）；
/// · 最大化状态切换时补窗口描边，避免无边框贴边时边缘发虚。
/// DataContext 由 App 注入（唯一 MainViewModel，修掉 0.28.0 双实例缺陷）。
/// </summary>
public partial class MainWindow : Window
{
    public MainWindow(MainViewModel vm)
    {
        InitializeComponent();
        DataContext = vm;
        StateChanged += (_, _) => SyncMaximizeChrome();
        vm.PropertyChanged += (_, e) =>
        {
            if (e.PropertyName is nameof(MainViewModel.IsNavCollapsed) or nameof(MainViewModel.NavWidth))
                SyncNavChrome(vm.IsNavCollapsed);
        };
        SyncNavChrome(vm.IsNavCollapsed);
    }

    /// <summary>
    /// 折叠按钮随页面栏宽度变化（按钮在外壳层以保证 UIA 可达）：
    /// 折叠态宽 44 且只留箭头（文字 Collapsed、箭头旋转 180°、自动化名称改「展开页面栏」）。
    /// </summary>
    private void SyncNavChrome(bool collapsed)
    {
        const double railWidth = 200;
        const double collapsedWidth = 64;

        NavCollapseButton.Width = collapsed ? collapsedWidth - 2 * 8 : railWidth - 2 * 8;
        NavCollapseLabel.Visibility = collapsed ? Visibility.Collapsed : Visibility.Visible;
        NavChevronRotation.Angle = collapsed ? 180 : 0;
        // 折叠态箭头在 36dp 内居中（展开态靠左与列表图标对齐）
        NavCollapseContent.HorizontalAlignment = collapsed
            ? System.Windows.HorizontalAlignment.Center
            : System.Windows.HorizontalAlignment.Left;
        NavCollapseButton.SetValue(
            System.Windows.Automation.AutomationProperties.NameProperty,
            collapsed ? "展开页面栏" : "收起页面栏");
        NavCollapseButton.ToolTip = collapsed ? "展开页面栏" : "收起页面栏";
    }

    private void SyncMaximizeChrome()
    {
        var maximized = WindowState == WindowState.Maximized;
        MaximizeBorder.Visibility = maximized ? Visibility.Visible : Visibility.Collapsed;
        MaximizeButton.Content = maximized ? "\uE923" : "\uE922";
        MaximizeButton.ToolTip = maximized ? "还原" : "最大化";
        // 无边框窗口最大化会溢出屏幕边缘 7~8px（系统给不可见边框留位），内缩避免裁内容
        RootGrid.Margin = maximized ? new Thickness(7) : new Thickness(0);
    }

    private void OnMinimizeClick(object sender, RoutedEventArgs e) => WindowState = WindowState.Minimized;

    private void OnMaximizeClick(object sender, RoutedEventArgs e) =>
        WindowState = WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;

    private void OnCloseClick(object sender, RoutedEventArgs e) => Close();

    protected override void OnClosing(CancelEventArgs e)
    {
        // 托盘常驻：点 X 仅隐藏；托盘「退出」先置 IsExiting 再 Shutdown，走 base 关闭
        if (!App.IsExiting)
        {
            e.Cancel = true;
            Hide();
            return;
        }
        base.OnClosing(e);
    }
}