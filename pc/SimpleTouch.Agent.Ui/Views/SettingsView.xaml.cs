using UserControl = System.Windows.Controls.UserControl;

namespace SimpleTouch.Agent.Ui.Views;

/// <summary>设置页：指针灵敏度 / 音频输出（镜像|驱动）/ 快捷键表。纯视图，逻辑全在 MainViewModel。</summary>
public partial class SettingsView : UserControl
{
    public SettingsView() => InitializeComponent();
}
