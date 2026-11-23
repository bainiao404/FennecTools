using UserControl = System.Windows.Controls.UserControl;

namespace SimpleTouch.Agent.Ui.Views;

/// <summary>连接页：设备选择 / 会话状态 / 启动-断开-诊断-重新配对。纯视图，逻辑全在 MainViewModel。</summary>
public partial class ConnectionView : UserControl
{
    public ConnectionView() => InitializeComponent();
}
