using UserControl = System.Windows.Controls.UserControl;

namespace SimpleTouch.Agent.Ui.Views;

/// <summary>剪贴板页（0.30.0）：状态行 + 同步开关 + 立即推送 + 推送记录表。纯视图。</summary>
public partial class ClipboardView : UserControl
{
    public ClipboardView() => InitializeComponent();
}