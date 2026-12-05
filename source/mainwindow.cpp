#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include <QMovie>
#include <algorithm>
#include <QMediaPlayer>
#include <QVideoSink>
#include <QImageReader>
#include <QMenuBar>
#include <QMimeData>
#include <QFileDialog>
#include <QShortcut>
#include <QClipboard>
#include <QSettings>
#include <QDesktopServices>
#include <QScreen>
#include <QMouseEvent>

// Natural, case-insensitive "less than" like File Explorer's Name sort: digit runs are compared by value
static bool naturalLess(const QString& a,const QString& b) {
	int i = 0, j = 0;
	while(i < a.length() && j < b.length()) {
		if(a[i].isDigit() && b[j].isDigit()) {
			int si = i, sj = j;
			while(i < a.length() && a[i].isDigit()) i++;
			while(j < b.length() && b[j].isDigit()) j++;
			QStringView da = QStringView(a).mid(si,i-si), db = QStringView(b).mid(sj,j-sj);
			while(da.length() > 1 && da[0] == '0') da = da.mid(1);
			while(db.length() > 1 && db[0] == '0') db = db.mid(1);
			if(da.length() != db.length()) return da.length() < db.length();
			int c = da.compare(db);
			if(c != 0) return c < 0;
		} else {
			QChar ca = a[i].toLower(), cb = b[j].toLower();
			if(ca != cb) return ca < cb;
			i++; j++;
		}
	}
	if((a.length()-i) != (b.length()-j)) return (a.length()-i) < (b.length()-j);
	return a.compare(b,Qt::CaseInsensitive) < 0;
}

MainWindow::MainWindow(QWidget *parent, QString path) : QMainWindow(parent), ui(new Ui::MainWindow) {
	QCoreApplication::setOrganizationName("unplugred");
	QCoreApplication::setOrganizationDomain("unplug.red");
	QCoreApplication::setApplicationName("borderless");
	QCoreApplication::setApplicationVersion("1.3.0");

	QSettings settings;
	ontop        = settings.value("ontop"       ,false).toBool();
	interpolated = settings.value("interpolated",true ).toBool();

	setAttribute(Qt::WA_TranslucentBackground);
	setWindowIcon(QIcon(":/dist/icon.png"));
	setAcceptDrops(true);
	setContextMenuPolicy(Qt::CustomContextMenu);
	ui->setupUi(this);
	setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
	ui->canvas->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
	//setStyleSheet("background-color: black;");
	connect(this,SIGNAL(customContextMenuRequested(QPoint)),this,SLOT(ShowContextMenu(QPoint)));
	if(ontop)
		setWindowFlags( windowFlags()| Qt::WindowStaysOnTopHint|Qt::X11BypassWindowManagerHint  |Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint);
	else
		setWindowFlags( windowFlags()                                                           |Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint);

	movieformats = "";
	formats      = "";
	videoformats = "*.webm *.mp4 *.m4v *.mkv *.mov ";
	QList<QByteArray> formatlist = QMovie      ::supportedFormats     ();
	foreach(QByteArray format, formatlist) movieformats += "*."+format+" ";
	                  formatlist = QImageReader::supportedImageFormats();
	foreach(QByteArray format, formatlist) formats      += "*."+format+" ";

	QShortcut *leftshortcut  = new QShortcut(Qt::Key_Left       ,this);
	QShortcut *rightshortcut = new QShortcut(Qt::Key_Right      ,this);
	QShortcut *copyshortcut  = new QShortcut(QKeySequence::Copy ,this);
	QShortcut *pasteshortcut = new QShortcut(QKeySequence::Paste,this);
	QShortcut *escshortcut   = new QShortcut(Qt::Key_Escape     ,this);
	connect(leftshortcut ,SIGNAL(activated()),this,SLOT(PrevFile()));
	connect(rightshortcut,SIGNAL(activated()),this,SLOT(NextFile()));
	connect(copyshortcut ,SIGNAL(activated()),this,SLOT(CopyFile()));
	connect(pasteshortcut,SIGNAL(activated()),this,SLOT(PasteFile()));
	connect(escshortcut  ,SIGNAL(activated()),this,SLOT(QuitApp()));
	QShortcut *deleteshortcut = new QShortcut(Qt::Key_Delete,this);
	connect(deleteshortcut,SIGNAL(activated()),this,SLOT(DeleteFile()));

	openfile        = new QAction(tr("Open"            ),this);
	nextfile        = new QAction(tr("Next"            ),this);
	prevfile        = new QAction(tr("Previous"        ),this);
	copyfile        = new QAction(tr("Copy"            ),this);
	pastefile       = new QAction(tr("Paste"           ),this);
	showinfolder    = new QAction(tr("Open folder"     ),this);
	nearestneighbor = new QAction(tr("Nearest neighbor"),this);
	alwaysontop     = new QAction(tr("Always on top"   ),this);
	quit            = new QAction(tr("Quit"            ),this);
	nextfile ->setShortcut(Qt::Key_Right      );
	prevfile ->setShortcut(Qt::Key_Left       );
	copyfile ->setShortcut(QKeySequence::Copy );
	pastefile->setShortcut(QKeySequence::Paste);
	quit     ->setShortcut(Qt::Key_Escape     );
	connect(openfile       ,SIGNAL(triggered()),this,SLOT(OpenFile           ()));
	connect(nextfile       ,SIGNAL(triggered()),this,SLOT(NextFile           ()));
	connect(prevfile       ,SIGNAL(triggered()),this,SLOT(PrevFile           ()));
	connect(copyfile       ,SIGNAL(triggered()),this,SLOT(CopyFile           ()));
	connect(pastefile      ,SIGNAL(triggered()),this,SLOT(PasteFile          ()));
	connect(showinfolder   ,SIGNAL(triggered()),this,SLOT(ShowInFolder       ()));
	connect(nearestneighbor,SIGNAL(triggered()),this,SLOT(ChangeInterpolation()));
	connect(alwaysontop    ,SIGNAL(triggered()),this,SLOT(AlwaysOnTop        ()));
	connect(quit           ,SIGNAL(triggered()),this,SLOT(QuitApp            ()));
	nearestneighbor->setCheckable(true);
	alwaysontop    ->setCheckable(true);
	nearestneighbor->setChecked(!interpolated);
	alwaysontop    ->setChecked(ontop);

	contextmenu = new QMenu(tr("Context menu"),this);
	contextmenu->addAction(openfile       );
	contextmenu->addAction(nextfile       );
	contextmenu->addAction(prevfile       );
	contextmenu->addSeparator();
	contextmenu->addAction(copyfile       );
	contextmenu->addAction(pastefile      );
	contextmenu->addAction(showinfolder   );
	contextmenu->addSeparator();
	contextmenu->addAction(nearestneighbor);
	contextmenu->addAction(alwaysontop    );
	contextmenu->addSeparator();
	contextmenu->addAction(quit           );

	player = new QMediaPlayer(this);
	sink   = new QVideoSink(this);
	player->setVideoSink(sink);
	player->setLoops(QMediaPlayer::Infinite);
	connect(sink,&QVideoSink::videoFrameChanged,this,&MainWindow::VideoFrameChanged);
	connect(player,&QMediaPlayer::errorOccurred,this,[this](QMediaPlayer::Error,const QString&) {
		if(video) {
			stopVideo();
			LoadImage("");
		}
	});

	if(!LoadImage(path)) LoadImage("");
}
MainWindow::~MainWindow() {
	delete ui;
}

bool MainWindow::LoadImage(QString path) {
	if(path.isEmpty()) {
		path = ":/source/init.png";
		if(!stock) {
			copyfile       ->setEnabled(false);
			showinfolder   ->setEnabled(false);
			nearestneighbor->setEnabled(false);
			nearestneighbor->setChecked(false);
			stock = true;
		}
	} else if(stock) {
		copyfile       ->setEnabled(true);
		showinfolder   ->setEnabled(true);
		nearestneighbor->setEnabled(true);
		nearestneighbor->setChecked(!interpolated);
		stock = false;
	}
	path = QFileInfo(path).canonicalFilePath();
	QString nameoffile = QFileInfo(path).fileName();

	nextpath = "";
	prevpath = "";
	currentpath = path;
	QDir dir = QFileInfo(path).dir();
	if(!dir.exists()) return false;
	// Sort like File Explorer's "Name" sort: case-insensitive, with numbers compared by value (img2 before img10)
	QStringList files = dir.entryList(QDir::Files|QDir::NoDotAndDotDot,QDir::NoSort);
	std::sort(files.begin(),files.end(),naturalLess);
	bool found = false;
	bool seekinglast = false;
	if(!stock) {
		foreach(QString filename, files) {
			if(filename == nameoffile) {
				found = true;
			} else if(compatible(filename) > 0) {
				if(found) {
					if(seekinglast) {
						prevpath = dir.absoluteFilePath(filename);
					} else {
						nextpath = dir.absoluteFilePath(filename);
						if(!prevpath.isEmpty()) {
							break;
						} else {
							prevpath = dir.absoluteFilePath(filename);
							seekinglast = true;
						}
					}
				} else {
					prevpath = dir.absoluteFilePath(filename);
					if(nextpath.isEmpty())
						nextpath = dir.absoluteFilePath(filename);
				}
			}
		}
	}
	if(!QFile::exists(path)) return false;
	if(nextpath.isEmpty()) {
		nextfile->setEnabled(false);
		prevfile->setEnabled(false);
	} else {
		nextfile->setEnabled(true);
		prevfile->setEnabled(true);
	}

	int kind = compatible(path);
	if(kind != 3) stopVideo();
	if(kind == 3) {
		animated = false;
		video = true;
		videopending = true;
		player->setSource(QUrl::fromLocalFile(path));
		player->play();
		// size is only known once the first frame arrives (see VideoFrameChanged)
		setWindowTitle(nameoffile);
		loopbegin = "";
		return true;
	}

	// Qt lists static webp among the movie formats; a one-frame QMovie can't be rescaled,
	// so single-frame files are loaded as a normal still image instead.
	if(kind == 2 && QImageReader(path).imageCount() == 1) kind = 1;
	animated = kind == 2;
	if(animated) {
		QMovie *movie = new QMovie(path);
		if(!movie->isValid()) return false;
		ui->canvas->setMovie(movie);
		movie->start();
		width  = movie->frameRect().width ();
		height = movie->frameRect().height();
	} else {
		img = QPixmap(path);
		if(img.isNull()) return false;
		width  = img.width ();
		height = img.height();
	}
	scaleimg();

	setWindowTitle(stock?"Borderless":nameoffile);
	loopbegin = "";
	return true;
}

void MainWindow::stopVideo() {
	if(!video) return;
	video = false;
	videopending = false;
	player->stop();
	player->setSource(QUrl());
}

void MainWindow::VideoFrameChanged(const QVideoFrame& frame) {
	if(!video || !frame.isValid()) return;
	QImage image = frame.toImage();
	if(image.isNull()) return;
	img = QPixmap::fromImage(image);
	if(videopending || image.width() != width || image.height() != height) {
		videopending = false;
		width  = img.width ();
		height = img.height();
		scaleimg();
	} else {
		interpolateimg();
	}
}

void MainWindow::scaleimg() {
	scale = stock?.25:1;
	if(!stock && zoomwidth > 0) scale = zoomwidth/width; // keep the width the user picked by scrolling

	QPoint center;
	QRect screen;
	if(initial) {
		center = QCursor::pos();
		initial = false;
	} else {
		center = geometry().center();
	}
	QScreen* screenptr = qApp->screenAt(center);
	if(screenptr == nullptr) screenptr = qApp->screens()[0];
	screen = screenptr->availableGeometry();

	if(width        < 32) scale = 32.0f/width ;
	if(height*scale < 32) scale = 32.0f/height;
	if(width *scale > screen.width ()) scale = (float)screen.width ()/width ;
	if(height*scale > screen.height()) scale = (float)screen.height()/height;
	int scaledwidth  = qRound(width *scale);
	int scaledheight = qRound(height*scale);
	int x = std::min(std::max(screen.left(),qRound((center.x()-scaledwidth *.5+1)*.5)*2)+scaledwidth ,screen.right ())-scaledwidth ;
	int y = std::min(std::max(screen.top (),qRound((center.y()-scaledheight*.5+1)*.5)*2)+scaledheight,screen.bottom())-scaledheight;
	interpolateimg();
	ui->canvas->setGeometry(0,0,scaledwidth,scaledheight);
	for(int i = 0; i < 2; ++i)
		setGeometry(        x,y,scaledwidth,scaledheight);
}

void MainWindow::interpolateimg() {
	if(animated) {
		ui->canvas->movie()->setScaledSize((interpolated||stock)?QSize(qRound(width*scale),qRound(height*scale)):QSize(width,height));
		ui->canvas->setScaledContents(!interpolated);
	} else {
		if(scale == 1)
			ui->canvas->setPixmap(img);
		else
			ui->canvas->setPixmap(img.scaled(qRound(width*scale),qRound(height*scale),Qt::IgnoreAspectRatio,(interpolated||stock)?Qt::SmoothTransformation:Qt::FastTransformation));
		ui->canvas->setScaledContents(false);
	}
	ui->canvas->updateGeometry();
}

void MainWindow::wheelEvent(QWheelEvent* event) {
	QPointF anchor = QPointF(
		(event->globalPosition().x()-geometry().left())/(width *scale),
		(event->globalPosition().y()-geometry().top ())/(height*scale));
	float oldscale = scale;
	scale += (event->angleDelta().y()*.2)/width;
	if(width *scale < 32) scale = 32.0f/width ;
	if(height*scale < 32) scale = 32.0f/height;
	if(scale == oldscale) { // horizontal scrolling or already at the size limit: leave the image where it is
		event->accept();
		return;
	}
	int scaledwidth  = qRound(width *scale);
	int scaledheight = qRound(height*scale);
	int x = event->globalPosition().x()-scaledwidth *anchor.x();
	int y = event->globalPosition().y()-scaledheight*anchor.y();
	if(!stock) zoomwidth = width*scale;
	interpolateimg();
	ui->canvas->setGeometry(0,0,scaledwidth,scaledheight);
	for(int i = 0; i < 2; ++i)
		setGeometry(        x,y,scaledwidth,scaledheight);
}

void MainWindow::ShowContextMenu(const QPoint &pos) {
	contextmenu->exec(mapToGlobal(pos));
}

void MainWindow::mousePressEvent(QMouseEvent* event) {
	// side buttons: back = previous image, forward = next image
	if(event->button() == Qt::BackButton) {
		PrevFile();
		event->accept();
		return;
	} else if(event->button() == Qt::ForwardButton) {
		NextFile();
		event->accept();
		return;
	}
	// left and right button held together: quit, like Esc
	if((event->buttons() & Qt::LeftButton) && (event->buttons() & Qt::RightButton)) {
		QuitApp();
		event->accept();
		return;
	}
	pressposglobal = event->globalPosition().toPoint();
	presspos = pressposglobal-geometry().topLeft();
	event->accept();
}
void MainWindow::mouseReleaseEvent(QMouseEvent* event) {
	if(event->button() == Qt::BackButton || event->button() == Qt::ForwardButton) {
		event->accept();
		return;
	}
	if((event->globalPosition().toPoint()-pressposglobal).manhattanLength() > 1) {
		event->accept();
	} else if(event->button() == Qt::MiddleButton) {
		QuitApp();
		event->accept();
	} else if(stock) {
		OpenFile();
		event->accept();
	}
}
void MainWindow::mouseMoveEvent(QMouseEvent* event) {
	if(!(event->buttons() & Qt::LeftButton)) { // only the left button drags the window
		event->accept();
		return;
	}
	move(event->globalPosition().x()-presspos.x(),event->globalPosition().y()-presspos.y());
	event->accept();
}

int MainWindow::compatible(QString path) {
	if(videoformats.contains("*"+path.toLower().right(path.length()-path.lastIndexOf("."))+" "))
		return 3;
	else if(movieformats.contains("*"+path.toLower().right(path.length()-path.lastIndexOf("."))+" "))
		return 2;
	else if(formats.contains("*"+path.toLower().right(path.length()-path.lastIndexOf("."))+" "))
		return 1;
	else
		return 0;
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
	const QMimeData* mimeData = event->mimeData();
	if(mimeData->hasUrls()) {
		QString path = mimeData->urls().at(0).toLocalFile();
		if(compatible(path) > 0) event->acceptProposedAction();
	}
}
void MainWindow::dropEvent(QDropEvent *event) {
	if(LoadImage(event->mimeData()->urls().at(0).toLocalFile()))
		event->acceptProposedAction();
	else
		LoadImage("");
}

void MainWindow::OpenFile() {
	QString path = QFileDialog::getOpenFileName(this,tr("Open image"),stock?QDir::homePath():QFileInfo(currentpath).absolutePath(),tr("Image files ("+(formats+videoformats).left(formats.length()+videoformats.length()-1).toLocal8Bit()+");;All files (*.*)"));
	if(!path    .isNull ()) if(!LoadImage(path)) LoadImage("");
}
void MainWindow::NextFile() {
	if(nextpath.isEmpty()) {
		if(!loopbegin.isEmpty()) LoadImage("");
		return;
	}
	if(!LoadImage(nextpath)) {
		if(loopbegin.isEmpty()) {
			if(QFile::exists(currentpath))
				loopbegin = currentpath;
			else if(prevpath.isEmpty())
				LoadImage("");
			else
				loopbegin = prevpath;
			NextFile();
		} else if(loopbegin == currentpath) {
			LoadImage("");
		} else {
			NextFile();
		}
	}
}
void MainWindow::PrevFile() {
	if(prevpath.isEmpty()) {
		if(!loopbegin.isEmpty()) LoadImage("");
		return;
	}
	if(!LoadImage(prevpath)) {
		if(loopbegin.isEmpty()) {
			if(QFile::exists(currentpath))
				loopbegin = currentpath;
			else if(nextpath.isEmpty())
				LoadImage("");
			else
				loopbegin = nextpath;
			PrevFile();
		} else if(loopbegin == currentpath) {
			LoadImage("");
		} else {
			PrevFile();
		}
	}
}
void MainWindow::CopyFile() {
	QApplication::clipboard()->setImage(video?img.toImage():QImage(currentpath),QClipboard::Clipboard);
}
void MainWindow::PasteFile() {
	if(!QApplication::clipboard()->mimeData()->hasImage()) return;

	stopVideo();
	animated = false;

	setWindowTitle("Borderless");

	img = qvariant_cast<QPixmap>(QApplication::clipboard()->mimeData()->imageData());
	if(img.isNull()) {
		LoadImage("");
		return;
	}
	width  = img.width ();
	height = img.height();

	scaleimg();

	nextpath    = "";
	prevpath    = "";
	currentpath = "";
	nextfile    ->setEnabled(false);
	prevfile    ->setEnabled(false);
	showinfolder->setEnabled(false);

	show();
}
void MainWindow::ShowInFolder() {
	QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(currentpath).absolutePath()));
}
void MainWindow::ChangeInterpolation() {
	interpolated = !interpolated;
	interpolateimg();
	saveSettings();
}
void MainWindow::AlwaysOnTop() {
	ontop = !ontop;
	saveSettings();
	if(ontop)
		setWindowFlags( windowFlags()| Qt::WindowStaysOnTopHint|Qt::X11BypassWindowManagerHint  |Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint);
	else
		setWindowFlags((windowFlags()^(Qt::WindowStaysOnTopHint|Qt::X11BypassWindowManagerHint))|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint);
	show();
}
void MainWindow::DeleteFile() {
	if(stock || currentpath.isEmpty() || !QFile::exists(currentpath)) return;
	QString target = currentpath;
	bool hasnext = !nextpath.isEmpty();

	// let go of the file so Windows allows it to be removed
	stopVideo();
	if(QMovie* movie = ui->canvas->movie()) {
		movie->stop();
		ui->canvas->clear();
		delete movie;
	}

	// moves it to the Recycle Bin / trash, so it can be restored
	if(!QFile::moveToTrash(target)) {
		LoadImage(target); // couldn't delete: show the image again
		return;
	}

	if(hasnext) NextFile();
	else LoadImage("");
}
void MainWindow::QuitApp() {
	QCoreApplication::exit();
}

void MainWindow::saveSettings() {
	QSettings settings;
	settings.setValue("version",QApplication::applicationVersion());
	settings.setValue("ontop",ontop);
	settings.setValue("interpolated",interpolated);
	settings.sync();
}
