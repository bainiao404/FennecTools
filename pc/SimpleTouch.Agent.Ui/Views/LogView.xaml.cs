using System.Collections.Specialized;
using System.Windows;
using UserControl = System.Windows.Controls.UserControl;
using ListBox = System.Windows.Controls.ListBox;
using SimpleTouch.Agent.Ui.ViewModels;

namespace SimpleTouch.Agent.Ui.Views;

/// <summary>
/// 日志页：订阅 LogLines.CollectionChanged 自动滚动到底（0.29.0 自主窗口 code-behind 迁入）。
/// DataContext 变化时先退订旧集合再订阅新集合——视图可能被 TabControl 反复重挂。
/// </summary>
public partial class LogView : UserControl
{
    private INotifyCollectionChanged? _observed;

    public LogView()
    {
        InitializeComponent();
        DataContextChanged += (_, _) => Rebind();
        Loaded += (_, _) => Rebind();
        Unloaded += (_, _) => Unsubscribe();
    }

    private void Rebind()
    {
        var target = (DataContext as MainViewModel)?.LogLines;
        if (ReferenceEquals(_observed, target)) return;
        Unsubscribe();
        if (target is null) return;
        _observed = target;
        _observed.CollectionChanged += OnLogLinesChanged;
        ScrollToEnd();
    }

    private void Unsubscribe()
    {
        if (_observed is null) return;
        _observed.CollectionChanged -= OnLogLinesChanged;
        _observed = null;
    }

    private void OnLogLinesChanged(object? sender, NotifyCollectionChangedEventArgs e) => ScrollToEnd();

    private void ScrollToEnd()
    {
        if (LogList.Items.Count == 0) return;
        LogList.ScrollIntoView(LogList.Items[^1]);
    }
}
