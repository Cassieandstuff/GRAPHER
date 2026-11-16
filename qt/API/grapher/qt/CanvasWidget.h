#pragma once
/// @file
/// @brief GRAPHER's Qt backend: a widget that feeds a grapher::Canvas Qt's input and paints its DrawList. It owns no
///        graph state; the host wires the canvas's callbacks.

#include <grapher/Canvas.h>
#include <grapher/Search.h>

#include <QImage>
#include <QPixmap>
#include <QPointF>
#include <QPointer>
#include <QWidget>

#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QPainter;
class QTimer;

namespace grapher::qt {

/// @brief Resolves an Image draw command's key to a picture; a null QImage draws nothing.
using ImageSource = std::function<QImage(const std::string& key)>;
/// @brief The same, told the size the picture is drawn at in device pixels: a host rendering a live view into a slot
///        (Canvas::ImageSlots) renders at that size, and again when a zoom changes it. What is rendered is the host's.
using SizedImageSource = std::function<QImage(const std::string& key, QSize pixels)>;

/// @brief Paint a draw list with QPainter (the widget's paint, and image export).
void Paint(QPainter& painter, const DrawList& list, const ImageSource& images = {});
void Paint(QPainter& painter, const DrawList& list, const SizedImageSource& images);
/// @brief Paint the commands [first, last) of a draw list (a layer of it: DrawList::still).
void PaintRange(QPainter& painter, const DrawList& list, std::size_t first, std::size_t last, const SizedImageSource& images = {});

class CanvasWidget : public QWidget {
    Q_OBJECT
public:
    explicit CanvasWidget(Canvas& canvas, QWidget* parent = nullptr);

    [[nodiscard]] Canvas& canvas() { return canvas_; }

    /// @brief Where node pictures come from (Node::image keys).
    void setImageSource(ImageSource images)
    {
        images_ = images ? SizedImageSource([f = std::move(images)](const std::string& key, QSize) { return f(key); }) : SizedImageSource{};
    }
    /// @brief The same, from a source told each picture's drawn size in device pixels.
    void setImageSource(SizedImageSource images) { images_ = std::move(images); }
    /// @brief The host navigates the view (its own middle-button and wheel handling, through Canvas::PanBy and
    ///        ZoomAbout): the widget then leaves the middle button and the wheel alone, and the right button only
    ///        asks for a context menu.
    void setHostNavigation(bool on);
    /// @brief Whether the widget handles Delete and Esc itself (the default). A host whose keys are commands turns this
    ///        off; key presses then go to the parent.
    void setOwnKeys(bool on) { ownKeys_ = on; }

    /// @name The minimap (bottom right, at most 240x180 or a quarter of the view): the whole graph, the part in view, the
    ///       selection and the rings; a click or drag there moves the view, and the wheel does nothing there.
    /// @{
    void setMinimapShown(bool on);
    [[nodiscard]] bool     minimapShown() const;
    [[nodiscard]] QWidget* minimap() const { return minimap_; }
    /// @}

    /// @name Search (a box over the top left): walking the hits (Up, Down) shows each, opening the groups around it, and
    ///       rings the rest; Enter keeps the hit (searchAccepted), Esc goes back to the view before (searchCancelled), and
    ///       leaving the box keeps the hit.
    /// @{
    using SearchFunction = std::function<SearchResult(std::string_view query)>;
    /// @brief How the box finds hits; unset = grapher::Search over the canvas's graph.
    void setSearchFunction(SearchFunction search) { search_ = std::move(search); }
    /// @param query what to type in; empty keeps what the box last held
    void openSearch(const QString& query = {});
    [[nodiscard]] QWidget* searchBox() const { return searchBox_; }
    /// @}

    /// @brief Keep a host's widget (a picker, a row of buttons) over a corner of the canvas; several in one corner stack.
    void addOverlay(QWidget* widget, Qt::Corner corner);

signals:
    /// @brief Any press or wheel, before the canvas sees it (a host closes an inline editor on it).
    void interacted();
    void nodeDoubleClicked(const QString& id);
    void edgeDoubleClicked(const QString& id);
    void emptyDoubleClicked(QPointF world);
    /// @brief A right click that did not pan. `kind`/`id` are what was under the pointer (see grapher::HitKind).
    void contextMenuRequested(QPoint globalPos, QPointF world, int kind, const QString& id);
    /// @brief The same right click, with the port or row under the pointer too.
    void contextMenuOn(QPoint globalPos, QPointF world, int kind, const QString& id, const QString& port, const QString& row);
    /// @brief A row with an action other than a Choice was clicked (a Choice opens its menu and sets its field itself).
    void rowClicked(const QString& node, const QString& row, QPoint globalPos);
    void rowDoubleClicked(const QString& node, const QString& row);
    void searchAccepted(const QString& node);
    void searchCancelled();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void leaveEvent(QEvent*) override;
    bool event(QEvent*) override;
    bool eventFilter(QObject* watched, QEvent* e) override;

private:
    void placeOverlays();
    /// @brief Put the widget an edit in place asks for over its row: Enter or leaving it commits (one step), Esc cancels.
    void openEditor(const EditRequest& edit);
    /// @brief Open the edit a gesture asked for, if any.
    void takeEdit();
    void runSearch();
    void goToHit(int row);
    void closeSearch(bool keep);

    QWidget*                                          minimap_   = nullptr;
    QPointer<QWidget>                                 editor_;
    QWidget*                                          searchBox_ = nullptr;
    QLineEdit*                                        query_     = nullptr;
    QListWidget*                                      hits_      = nullptr;
    QLabel*                                           count_     = nullptr;
    SearchFunction                                    search_;
    std::vector<std::string>                          hitIds_;
    Camera                                            beforeSearch_;
    NodeSet                                           selectedBefore_;
    std::unordered_map<std::string, Color>            ringsBefore_;
    std::vector<std::pair<QPointer<QWidget>, Qt::Corner>> overlays_;

    Canvas&     canvas_;
    QPointF     rightDown_;
    std::string refusedTip_;   ///< the refusal shown at the pointer while a wire is dragged (Canvas::Refused)
    SizedImageSource images_;
    bool        hostNavigation_ = false;
    bool        ownKeys_        = true;
    QTimer*     routeWatch_     = nullptr;   ///< while a background route runs: repaints when it is done
    QPixmap     still_;                      ///< during a drag: the picture of what keeps still (DrawList::still)
    std::size_t stillKey_       = 0;         ///< the key that picture was painted for; 0 = none
};

} // namespace grapher::qt
