// toonzscript: headless command line runner for OpenToonz scripts.
//
//   toonzscript [options] script.js [script args...]
//   toonzscript [options] -e "code" [script args...]
//   toonzscript [options] -            (read script from stdin)
//
// Options:
//   --stuff <dir>   OpenToonz stuff folder (otherwise $TOONZROOT, otherwise
//                   the folder registered in ~/.config/OpenToonz)
//   -h, --help

// TnzLib includes
#include "toonz/toonzfolders.h"
#include "toonz/preferences.h"
#include "toonz/tproject.h"
#include "toonz/toonzscene.h"
#include "toonz/tcamera.h"
#include "toonz/imagestyles.h"
#include "toonz/scriptbinding.h"
#include "toonz/scriptbinding_files.h"

// TnzImage / Sound
#include "tnzimage.h"
#include "tnzsound.h"

// TnzBase includes
#include "tenv.h"
#include "tunit.h"
#include "tpassivecachemanager.h"
#include "trenderer.h"

// TnzCore includes
#include "tsystem.h"
#include "tthread.h"
#include "timagecache.h"
#include "tiio_std.h"
#include "tvectorbrushstyle.h"
#include "tsimplecolorstyles.h"
#include "tpalette.h"
#include "tfilepath.h"

// TnzQt includes
#include "toonzqt/pluginloader.h"

#include "eglofflinegl.h"
#include "thirdparty.h"

#include <QApplication>
#include <QGuiApplication>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QScriptEngine>
#include <QScriptProgram>
#include <QScriptContextInfo>
#include <QDir>
#include <QScriptValueIterator>
#include <QStringList>

#include <cstdio>
#include <cstdlib>
#include <iostream>

DV_IMPORT_API void initStdFx();
DV_IMPORT_API void initColorFx();

namespace {

const char *rootVarName     = "TOONZROOT";
const char *systemVarPrefix = "TOONZ";

int g_exitCode       = 0;
bool g_exitRequested = false;

double currentCameraSize = 12;
double getCurrentCameraSize() { return currentCameraSize; }

QString valueToString(const QScriptValue &v, bool quote, int depth = 0) {
  if (v.isArray()) {
    QString s   = "[";
    quint32 len = v.property("length").toUInt32();
    for (quint32 i = 0; i < len; ++i) {
      if (i) s += ",";
      s += valueToString(v.property(i), true, depth + 1);
    }
    return s + "]";
  }
  if (v.isString()) return quote ? "\"" + v.toString() + "\"" : v.toString();
  if (v.isBool()) return v.toBool() ? "true" : "false";
  if (v.isObject() && !v.isFunction() && !v.isQObject() && !v.isError() &&
      depth < 4) {
    QString s = "{";
    QScriptValueIterator it(v);
    bool first = true;
    while (it.hasNext()) {
      it.next();
      if (!first) s += ",";
      first = false;
      s += it.name() + ":" + valueToString(it.value(), true, depth + 1);
    }
    return s + "}";
  }
  return v.toString();
}

QString joinArgs(QScriptContext *ctx) {
  QString out;
  for (int i = 0; i < ctx->argumentCount(); ++i) {
    if (i) out += " ";
    out += valueToString(ctx->argument(i), false);
  }
  return out;
}

QScriptValue printFn(QScriptContext *ctx, QScriptEngine *eng) {
  QByteArray b = joinArgs(ctx).toUtf8();
  fwrite(b.constData(), 1, b.size(), stdout);
  fputc('\n', stdout);
  fflush(stdout);
  return eng->undefinedValue();
}

QScriptValue warningFn(QScriptContext *ctx, QScriptEngine *eng) {
  QByteArray b = joinArgs(ctx).toUtf8();
  fputs("warning: ", stderr);
  fwrite(b.constData(), 1, b.size(), stderr);
  fputc('\n', stderr);
  fflush(stderr);
  return eng->undefinedValue();
}

QScriptValue exitFn(QScriptContext *ctx, QScriptEngine *eng) {
  g_exitCode      = ctx->argumentCount() > 0 ? ctx->argument(0).toInt32() : 0;
  g_exitRequested = true;
  eng->abortEvaluation();
  return eng->undefinedValue();
}

QScriptValue runFn(QScriptContext *ctx, QScriptEngine *eng) {
  if (ctx->argumentCount() != 1)
    return ctx->throwError("run(path): expected one parameter");
  QString path = ctx->argument(0).toString();
  if (TScriptBinding::FilePath *fp =
          qscriptvalue_cast<TScriptBinding::FilePath *>(ctx->argument(0)))
    path = fp->toString().toString();
  QFileInfo fi(path);
  if (fi.isRelative()) {
    // resolve relative to the calling script
    QString caller = QScriptContextInfo(ctx->parentContext()).fileName();
    if (!caller.isEmpty() && QFileInfo(caller).exists())
      fi = QFileInfo(QFileInfo(caller).absoluteDir(), path);
  }
  QFile file(fi.absoluteFilePath());
  if (!file.open(QIODevice::ReadOnly))
    return ctx->throwError("can't read file " + fi.absoluteFilePath());
  QString code = QTextStream(&file).readAll();
  if (QScriptContext *parent = ctx->parentContext()) {
    ctx->setActivationObject(parent->activationObject());
    ctx->setThisObject(parent->thisObject());
  }
  return eng->evaluate(code, fi.absoluteFilePath());
}

QScriptValue readFileFn(QScriptContext *ctx, QScriptEngine *eng) {
  QFile f(ctx->argument(0).toString());
  if (!f.open(QIODevice::ReadOnly))
    return ctx->throwError("can't read file " + ctx->argument(0).toString());
  return QString::fromUtf8(f.readAll());
}

QScriptValue writeFileFn(QScriptContext *ctx, QScriptEngine *eng) {
  QFile f(ctx->argument(0).toString());
  if (!f.open(QIODevice::WriteOnly))
    return ctx->throwError("can't write file " + ctx->argument(0).toString());
  f.write(ctx->argument(1).toString().toUtf8());
  return eng->undefinedValue();
}

void usage() {
  std::cerr
      << "usage: toonzscript [--stuff DIR] (script.js | -e CODE | -) [args...]\n"
         "Runs an OpenToonz script headless (QT_QPA_PLATFORM defaults to "
         "offscreen).\n"
         "Globals: print, warning, run, exit, args, readFile, writeFile and "
         "the OpenToonz bindings (Scene, Level, Image, Palette, "
         "VectorBuilder, ...).\n";
}

}  // namespace

int main(int argc, char *argv[]) {
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");

  QString stuffDir, code, scriptPath;
  bool haveCode = false, readStdin = false;
  QStringList scriptArgs;
  int i = 1;
  for (; i < argc; ++i) {
    QString a = QString::fromLocal8Bit(argv[i]);
    if (a == "-h" || a == "--help") {
      usage();
      return 0;
    } else if (a == "--stuff" && i + 1 < argc) {
      stuffDir = QString::fromLocal8Bit(argv[++i]);
    } else if (a == "-e" && i + 1 < argc) {
      code     = QString::fromLocal8Bit(argv[++i]);
      haveCode = true;
      ++i;
      break;
    } else if (a == "-") {
      readStdin = true;
      ++i;
      break;
    } else {
      scriptPath = a;
      ++i;
      break;
    }
  }
  for (; i < argc; ++i) scriptArgs << QString::fromLocal8Bit(argv[i]);
  if (!haveCode && !readStdin && scriptPath.isEmpty()) {
    usage();
    return 2;
  }
  if (stuffDir.isEmpty()) stuffDir = qEnvironmentVariable("TOONZROOT");

  int qargc = 1;
  QApplication app(qargc, argv);
  setlocale(LC_NUMERIC, "C");

  TThread::init();
  TEnv::setRootVarName(rootVarName);
  TEnv::setSystemVarPrefix(systemVarPrefix);
  TEnv::setApplicationFileName(argv[0]);
  TEnv::initUserStuffDir();
  if (!stuffDir.isEmpty()) {
    // like tcomposer -TOONZROOT: also redirects PROFILES, PROJECTS, CONFIG...
    QString abs = QFileInfo(stuffDir).absoluteFilePath();
    TEnv::setStuffDir(TFilePath(abs));
    TEnv::setArgPathValue(rootVarName, abs.toStdString());
  }

  QCoreApplication::setOrganizationName("OpenToonz");
  QCoreApplication::setApplicationName(
      QString::fromStdString(TEnv::getApplicationName()));
  TSystem::hasMainLoop(true);

  TFilePath stuff = TEnv::getStuffDir();
  if (stuff == TFilePath() || !TFileStatus(stuff).isDirectory()) {
    std::cerr << "toonzscript: stuff folder not found ("
              << stuff.getQString().toStdString()
              << "); use --stuff DIR or $TOONZROOT\n";
    return 3;
  }

  Preferences::instance();
  TMeasureManager::instance()->addCameraMeasures(getCurrentCameraSize);

  TFilePathSet fps = ToonzFolder::getProjectsFolders();
  for (const TFilePath &p : fps) TProjectManager::instance()->addProjectsRoot(p);
  // scenes outside any project are loaded/saved against the sandbox project
  TProjectManager::instance()->createSandboxIfNeeded();

  TFilePath libraryFolder = ToonzFolder::getLibraryFolder();
  TRasterImagePatternStrokeStyle::setRootDir(libraryFolder);
  TVectorImagePatternStrokeStyle::setRootDir(libraryFolder);
  TVectorBrushStyle::setRootDir(libraryFolder);
  TPalette::setRootDir(libraryFolder);
  TImageStyle::setLibraryDir(libraryFolder);
  TFilePath cacheRoot = ToonzFolder::getCacheRootFolder();
  if (cacheRoot.isEmpty()) cacheRoot = stuff + "cache";
  TImageCache::instance()->setRootDir(cacheRoot);

  // Qt can't create GL contexts without a windowing system: render vectors
  // through a surfaceless EGL context instead.
  QString glMode = qEnvironmentVariable("TOONZSCRIPT_GL");
  if (glMode == "egl" ||
      (glMode.isEmpty() && QGuiApplication::platformName() == "offscreen")) {
    if (!installEglOfflineGL())
      std::cerr << "toonzscript: warning: EGL unavailable, vector rendering "
                   "will not work\n";
  }

  // movie formats (mp4, webm, gif...) are written through the ffmpeg binary
  if (!ThirdParty::findFFmpeg(Preferences::instance()->getFfmpegPath())) {
    QString dir = ThirdParty::autodetectFFmpeg();
    if (!dir.isEmpty()) ThirdParty::setFFmpegDir(dir);
  }

  initImageIo();
  Tiio::defineStd();
  initSoundIo();
  initStdFx();
  initColorFx();
  TRenderer::initialize();
  TPassiveCacheManager::instance()->setEnabled(false);

  QScriptEngine engine;
  QScriptValue global = engine.globalObject();
  global.setProperty("print", engine.newFunction(printFn));
  global.setProperty("warning", engine.newFunction(warningFn));
  global.setProperty("run", engine.newFunction(runFn));
  global.setProperty("exit", engine.newFunction(exitFn));
  global.setProperty("readFile", engine.newFunction(readFileFn));
  global.setProperty("writeFile", engine.newFunction(writeFileFn));
  global.setProperty("void", engine.newQObject(new TScriptBinding::Void(),
                                               QScriptEngine::AutoOwnership));
  QScriptValue argsArr = engine.newArray(scriptArgs.size());
  for (int k = 0; k < scriptArgs.size(); ++k)
    argsArr.setProperty(k, scriptArgs[k]);
  global.setProperty("args", argsArr);
  TScriptBinding::bindAll(engine);

  QString fileName = "<eval>";
  if (readStdin) {
    QTextStream in(stdin);
    code     = in.readAll();
    fileName = "<stdin>";
  } else if (!haveCode) {
    QFile f(scriptPath);
    if (!f.open(QIODevice::ReadOnly)) {
      std::cerr << "toonzscript: can't read " << scriptPath.toStdString()
                << "\n";
      return 2;
    }
    code     = QString::fromUtf8(f.readAll());
    fileName = QFileInfo(scriptPath).absoluteFilePath();
    if (code.startsWith("#!")) code.insert(0, "//");
  }
  global.setProperty("scriptPath", fileName);

  QScriptValue result = engine.evaluate(code, fileName);
  int rc              = 0;
  if (g_exitRequested) {
    rc = g_exitCode;
  } else if (engine.hasUncaughtException()) {
    QScriptValue exc = engine.uncaughtException();
    std::cerr << "toonzscript: uncaught exception at "
              << fileName.toStdString() << ":"
              << engine.uncaughtExceptionLineNumber() << ": "
              << exc.toString().toStdString() << "\n";
    for (const QString &l : engine.uncaughtExceptionBacktrace())
      std::cerr << "    at " << l.toStdString() << "\n";
    rc = 1;
  } else if (haveCode && !result.isUndefined() &&
             !qscriptvalue_cast<TScriptBinding::Void *>(result)) {
    std::cout << valueToString(result, true).toStdString() << std::endl;
  }
  fflush(stdout);
  // Avoid crashes in static destructors of the toonz libraries.
  std::_Exit(rc);
}
