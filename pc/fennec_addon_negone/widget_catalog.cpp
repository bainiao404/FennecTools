#include "widget_catalog.h"

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <utility>

#include "web_search.h"

namespace fennec::negone {
namespace {

WidgetDescriptor make(QString type, QString title, QString description, QString category,
                      QSize default_size, QVector<QSize> allowed_sizes,
                      bool show_header = true, bool compact = false) {
    WidgetDescriptor descriptor;
    descriptor.type = std::move(type);
    descriptor.source = WidgetSource::Builtin;
    descriptor.title = std::move(title);
    descriptor.description = std::move(description);
    descriptor.category = std::move(category);
    descriptor.default_size = default_size;
    descriptor.allowed_sizes = std::move(allowed_sizes);
    descriptor.show_header = show_header;
    descriptor.compact = compact;
    return descriptor;
}

WidgetDescriptor todo_descriptor() {
    auto descriptor = make(
        QStringLiteral("todo"), QStringLiteral("待办"),
        QStringLiteral("勾选式待办清单，可调整竖向高度"), QStringLiteral("效率"),
        QSize(4, 2), {QSize(4, 2), QSize(4, 3), QSize(4, 4), QSize(4, 5),
                       QSize(4, 6), QSize(2, 2), QSize(2, 3), QSize(2, 4),
                       QSize(2, 5), QSize(2, 6)});
    descriptor.config_schema = QJsonObject{
        {QStringLiteral("fields"),
         QJsonArray{
             QJsonObject{{QStringLiteral("key"), QStringLiteral("gridHeight")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("竖向网格高度（格）")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("2"), QStringLiteral("3"),
                                     QStringLiteral("4"), QStringLiteral("5"),
                                     QStringLiteral("6")}},
                         {QStringLiteral("default"), QStringLiteral("2")}},
         }},
    };
    return descriptor;
}

WidgetDescriptor clipboard_descriptor() {
    auto descriptor = make(
        QStringLiteral("clipboard"), QStringLiteral("剪贴板"),
        QStringLiteral("PC/安卓双表历史、复制、置顶与管理，可调整竖向高度"), QStringLiteral("设备"),
        QSize(4, 2), {QSize(4, 1), QSize(4, 2), QSize(4, 3), QSize(4, 4),
                       QSize(4, 5), QSize(4, 6), QSize(2, 2), QSize(2, 3),
                       QSize(2, 4), QSize(2, 5), QSize(2, 6)});
    descriptor.config_schema = QJsonObject{
        {QStringLiteral("fields"),
         QJsonArray{
             QJsonObject{{QStringLiteral("key"), QStringLiteral("gridHeight")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("竖向网格高度（格）")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("1"), QStringLiteral("2"),
                                     QStringLiteral("3"), QStringLiteral("4"),
                                     QStringLiteral("5"), QStringLiteral("6")}},
                         {QStringLiteral("default"), QStringLiteral("2")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("table")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("默认表")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("pc"), QStringLiteral("android")}},
                         {QStringLiteral("default"), QStringLiteral("pc")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("rows")},
                         {QStringLiteral("type"), QStringLiteral("number")},
                         {QStringLiteral("label"), QStringLiteral("历史行数")},
                         {QStringLiteral("min"), 0},
                         {QStringLiteral("max"), 20},
                         {QStringLiteral("default"), 6}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("showImages")},
                         {QStringLiteral("type"), QStringLiteral("bool")},
                         {QStringLiteral("label"), QStringLiteral("显示图片条目")},
                         {QStringLiteral("default"), true}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("showTime")},
                         {QStringLiteral("type"), QStringLiteral("bool")},
                         {QStringLiteral("label"), QStringLiteral("显示时间")},
                         {QStringLiteral("default"), false}},
         }},
    };
    return descriptor;
}


WidgetDescriptor resources_descriptor() {
    auto descriptor = make(
        QStringLiteral("resources"), QStringLiteral("系统资源"),
        QStringLiteral("CPU、内存、显卡、显存、磁盘与网络占用"), QStringLiteral("系统"),
        QSize(4, 2), {QSize(4, 2), QSize(4, 3), QSize(4, 4), QSize(2, 2),
                       QSize(2, 3), QSize(2, 4)});
    descriptor.config_schema = QJsonObject{
        {QStringLiteral("fields"),
         QJsonArray{
             QJsonObject{{QStringLiteral("key"), QStringLiteral("size")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("组件尺寸")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("4×2"), QStringLiteral("4×3"),
                                     QStringLiteral("4×4"), QStringLiteral("2×2"),
                                     QStringLiteral("2×3"), QStringLiteral("2×4")}},
                         {QStringLiteral("default"), QStringLiteral("4×2")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("style")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("显示样式")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("条形进度"),
                                     QStringLiteral("环形仪表"),
                                     QStringLiteral("数字表")}},
                         {QStringLiteral("default"), QStringLiteral("条形进度")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("interval")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("刷新间隔")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("1 秒"), QStringLiteral("2 秒"),
                                     QStringLiteral("5 秒")}},
                         {QStringLiteral("default"), QStringLiteral("2 秒")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("gpu")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("显卡序号")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("主显卡"), QStringLiteral("GPU 1"),
                                     QStringLiteral("GPU 2"), QStringLiteral("GPU 3")}},
                         {QStringLiteral("default"), QStringLiteral("主显卡")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("showHistory")},
                         {QStringLiteral("type"), QStringLiteral("bool")},
                         {QStringLiteral("label"), QStringLiteral("历史曲线（仅条形）")},
                         {QStringLiteral("default"), true}},
         }},
    };
    return descriptor;
}

WidgetDescriptor websearch_descriptor() {
    auto descriptor = make(
        QStringLiteral("websearch"), QStringLiteral("网页搜索"),
        QStringLiteral("搜索关键词或打开网址，可切换浏览器与搜索引擎"), QStringLiteral("效率"),
        QSize(4, 1), {QSize(4, 1), QSize(4, 2)});
    descriptor.config_schema = QJsonObject{
        {QStringLiteral("fields"),
         QJsonArray{
             QJsonObject{{QStringLiteral("key"), QStringLiteral("size")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("组件尺寸")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("4×1"), QStringLiteral("4×2")}},
                         {QStringLiteral("default"), QStringLiteral("4×1")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("layout")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("内容组合")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("纯搜索条"),
                                     QStringLiteral("最近搜索"),
                                     QStringLiteral("常用网站"),
                                     QStringLiteral("最近+常用")}},
                         {QStringLiteral("default"), QStringLiteral("纯搜索条")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("engine")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("搜索引擎")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("Google"), QStringLiteral("百度"),
                                     QStringLiteral("Bing"), QStringLiteral("自定义")}},
                         {QStringLiteral("default"), QStringLiteral("Google")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("suggestions")},
                         {QStringLiteral("type"), QStringLiteral("bool")},
                         {QStringLiteral("label"),
                          QStringLiteral("输入时显示搜索建议")},
                         {QStringLiteral("default"), true}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("searchTemplate")},
                         {QStringLiteral("type"), QStringLiteral("text")},
                         {QStringLiteral("label"),
                          QStringLiteral("自定义搜索 URL（%s=关键词）")},
                         {QStringLiteral("default"),
                          QStringLiteral("https://www.google.com/search?q=%s")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("sites")},
                         {QStringLiteral("type"), QStringLiteral("textarea")},
                         {QStringLiteral("label"),
                          QStringLiteral("常用网站（每行 名称|网址）")},
                         {QStringLiteral("default"), web_search_default_sites_text()}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("browserPath")},
                         {QStringLiteral("type"), QStringLiteral("file")},
                         {QStringLiteral("label"),
                          QStringLiteral("指定浏览器程序（留空=系统默认）")},
                         {QStringLiteral("default"), QString()}},
         }},
    };
    return descriptor;
}

WidgetDescriptor bookmarks_descriptor() {
    auto descriptor = make(
        QStringLiteral("bookmarks"), QStringLiteral("书签收藏"),
        QStringLiteral("本机浏览器书签，支持列表/树状浏览与搜索"),
        QStringLiteral("效率"), QSize(4, 4),
        {QSize(4, 2), QSize(4, 3), QSize(4, 4), QSize(4, 5), QSize(4, 6)});
    descriptor.config_schema = QJsonObject{
        {QStringLiteral("fields"),
         QJsonArray{
             QJsonObject{{QStringLiteral("key"), QStringLiteral("size")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("组件尺寸")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("4×2"), QStringLiteral("4×3"),
                                     QStringLiteral("4×4"), QStringLiteral("4×5"),
                                     QStringLiteral("4×6")}},
                         {QStringLiteral("default"), QStringLiteral("4×4")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("viewMode")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("显示方式")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("列表"),
                                     QStringLiteral("树状图")}},
                         {QStringLiteral("default"), QStringLiteral("列表")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("openMode")},
                         {QStringLiteral("type"), QStringLiteral("select")},
                         {QStringLiteral("label"), QStringLiteral("打开方式")},
                         {QStringLiteral("options"),
                          QJsonArray{QStringLiteral("系统默认浏览器"),
                                     QStringLiteral("书签所属浏览器"),
                                     QStringLiteral("指定浏览器")}},
                         {QStringLiteral("default"),
                          QStringLiteral("系统默认浏览器")}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("browserPath")},
                         {QStringLiteral("type"), QStringLiteral("file")},
                         {QStringLiteral("label"),
                          QStringLiteral("指定浏览器程序（留空=系统默认）")},
                         {QStringLiteral("default"), QString()}},
         }},
    };
    return descriptor;
}

const QVector<WidgetDescriptor>& catalog() {
    static const QVector<WidgetDescriptor> kCatalog = {
        make(QStringLiteral("clock"), QStringLiteral("时钟"), QStringLiteral("当前时间与日期"),
             QStringLiteral("效率"), QSize(2, 1),
             {QSize(2, 1), QSize(2, 2), QSize(4, 1), QSize(4, 2)}),
        make(QStringLiteral("note"), QStringLiteral("便签"),
             QStringLiteral("随手记录一段文字"), QStringLiteral("效率"), QSize(2, 2),
             {QSize(2, 2), QSize(4, 1), QSize(4, 2), QSize(4, 4)}),
        todo_descriptor(),
        make(QStringLiteral("system"), QStringLiteral("系统快捷开关"),
             QStringLiteral("静音、截图、锁屏与设置"), QStringLiteral("系统"), QSize(4, 1),
             {QSize(2, 1), QSize(4, 1)}),
        make(QStringLiteral("shortcut"), QStringLiteral("快捷方式"),
             QStringLiteral("打开应用、文件或网址"), QStringLiteral("快捷方式"),
             QSize(1, 1), {QSize(1, 1), QSize(2, 1)}, false, true),
        make(QStringLiteral("folder"), QStringLiteral("磁贴组"),
             QStringLiteral("合并收纳多个快捷方式"), QStringLiteral("快捷方式"),
             QSize(1, 1), {QSize(1, 1), QSize(2, 1), QSize(2, 2)}, false, true),
        make(QStringLiteral("device"), QStringLiteral("设备状态"),
             QStringLiteral("连接、链路与快捷操作"), QStringLiteral("设备"), QSize(4, 2),
             {QSize(4, 2), QSize(2, 2), QSize(4, 1)}),
        clipboard_descriptor(),
        resources_descriptor(),
        websearch_descriptor(),
        bookmarks_descriptor(),
        make(QStringLiteral("messages"), QStringLiteral("最近消息"),
             QStringLiteral("最近会话与未读"), QStringLiteral("消息"), QSize(4, 2),
             {QSize(4, 2), QSize(4, 4)}),
        make(QStringLiteral("transfer"), QStringLiteral("文件传输"),
             QStringLiteral("进度、取消与历史"), QStringLiteral("文件"), QSize(4, 2),
             {QSize(4, 2), QSize(4, 1)}),
        make(QStringLiteral("shared"), QStringLiteral("共享目录"),
             QStringLiteral("打开共享根或接收目录"), QStringLiteral("文件"), QSize(4, 2),
             {QSize(4, 2), QSize(4, 1)}),
        make(QStringLiteral("commands"), QStringLiteral("快捷指令"),
             QStringLiteral("主程序命令面板"), QStringLiteral("快捷方式"), QSize(4, 2),
             {QSize(4, 2), QSize(2, 2)}),
        make(QStringLiteral("recent"), QStringLiteral("最近文件"),
             QStringLiteral("Windows 最近打开的文件"), QStringLiteral("内容"), QSize(4, 2),
             {QSize(4, 2), QSize(4, 4)}),
        make(QStringLiteral("photo"), QStringLiteral("照片相框"),
             QStringLiteral("本地文件夹轮播"), QStringLiteral("内容"), QSize(2, 2),
             {QSize(2, 2), QSize(4, 2), QSize(4, 4)}),
        make(QStringLiteral("weather"), QStringLiteral("天气"),
             QStringLiteral("Open-Meteo，需手动设置城市"), QStringLiteral("内容"),
             QSize(2, 2), {QSize(2, 2), QSize(4, 2)}, false),
        make(QStringLiteral("github"), QStringLiteral("GitHub 贡献"),
             QStringLiteral("公开贡献热力图，需设置 GitHub 用户名"), QStringLiteral("内容"),
             QSize(4, 2), {QSize(4, 2)}, false),
        make(QStringLiteral("media"), QStringLiteral("媒体控制"),
             QStringLiteral("系统媒体键（播放/切换）"), QStringLiteral("内容"), QSize(4, 2),
             {QSize(4, 2), QSize(2, 2)}),
    };
    return kCatalog;
}

}  // namespace

QVector<WidgetDescriptor> WidgetCatalog::all() { return catalog(); }

const WidgetDescriptor* WidgetCatalog::find(const QString& type) {
    for (const auto& descriptor : catalog()) {
        if (descriptor.type == type) return &descriptor;
    }
    return nullptr;
}

QString WidgetCatalog::title_for(const QString& type) {
    const auto* descriptor = find(type);
    return descriptor != nullptr ? descriptor->title : QStringLiteral("未知组件");
}

QVector<QSize> WidgetCatalog::sizes_for(const QString& type) {
    const auto* descriptor = find(type);
    if (descriptor != nullptr) return descriptor->allowed_sizes;
    return {QSize(1, 1), QSize(2, 1), QSize(2, 2), QSize(4, 1), QSize(4, 2),
            QSize(4, 4)};
}

bool WidgetCatalog::supports_size(const QString& type, int w, int h) {
    const auto sizes = sizes_for(type);
    return std::any_of(sizes.begin(), sizes.end(), [w, h](const QSize& size) {
        return size.width() == w && size.height() == h;
    });
}

}  // namespace fennec::negone