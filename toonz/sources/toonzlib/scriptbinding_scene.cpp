

#include "toonz/scriptbinding_scene.h"
#include "toonz/scriptbinding_level.h"
#include "toonz/scriptbinding_files.h"
#include "toonz/txshleveltypes.h"

#include "tsystem.h"
#include "tfiletype.h"

#include "toonz/tproject.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/levelset.h"
#include "toonz/scriptbinding_palette.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectid.h"
#include "toonz/txshcolumn.h"
#include "toonz/movierenderer.h"
#include "toonz/scenefx.h"
#include "toonz/stage.h"
#include "toutputproperties.h"
#include "tdoubleparam.h"
#include "tdoublekeyframe.h"
#include "trenderer.h"
#include "tfx.h"

#include <QEventLoop>
#include <QFileInfo>
#include <QRegExp>
#include <QScriptValueIterator>

namespace TScriptBinding {

Scene::Scene() {
  m_scene = new ToonzScene();
  TProjectManager::instance()->initializeScene(m_scene);
}

Scene::~Scene() { delete m_scene; }

QScriptValue Scene::ctor(QScriptContext *context, QScriptEngine *engine) {
  QScriptValue obj = create(engine, new Scene());
  if (context->argumentCount() == 1) {
    return obj.property("load").call(obj, context->argumentsObject());
  }
  return obj;
}

QScriptValue Scene::toString() {
  return QString("Scene (%1 frames)").arg(getFrameCount());
}

int Scene::getFrameCount() { return m_scene->getFrameCount(); }

int Scene::getColumnCount() { return m_scene->getXsheet()->getColumnCount(); }

QScriptValue Scene::load(const QScriptValue &fpArg) {
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), fpArg, fp);
  if (err.isError()) return err;
  if (!fp.isAbsolute())
    fp = TProjectManager::instance()->getCurrentProject()->getScenesPath() + fp;
  try {
    if (!TSystem::doesExistFileOrLevel(fp)) {
      return context()->throwError(
          tr("File %1 doesn't exist").arg(fpArg.toString()));
    }
    if (!TProjectManager::instance()->loadSceneProject(fp))
      return context()->throwError(
          tr("Can't find the project of scene %1").arg(fpArg.toString()));
    m_scene->load(fp);
    return context()->thisObject();
  } catch (...) {
    return context()->throwError(
        tr("Exception reading %1").arg(fpArg.toString()));
  }
}

QScriptValue Scene::save(const QScriptValue &fpArg) {
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), fpArg, fp);
  if (err.isError()) return err;
  if (!fp.isAbsolute())
    fp = TProjectManager::instance()->getCurrentProject()->getScenesPath() + fp;
  try {
    // Save the modified levels too, so the .tnz is self-contained: levels
    // created by scripts (default path "+drawings/...") go next to the scene.
    m_scene->setScenePath(fp);
    std::vector<TXshLevel *> levels;
    m_scene->getLevelSet()->listLevels(levels);
    for (TXshLevel *xl : levels) {
      TXshSimpleLevel *sl = xl->getSimpleLevel();
      if (!sl || !sl->getDirtyFlag() || sl->getFrameCount() == 0) continue;
      TFilePath lp = sl->getPath();
      if (lp.isEmpty() || lp.getWideString()[0] == L'+') {
        std::string ext = lp.isEmpty() ? "pli" : lp.getType();
        sl->setPath(TFilePath("$scenefolder") +
                    TFilePath(sl->getName() + L"." + ::to_wstring(ext)),
                    true);
      }
      sl->save(m_scene->decodeFilePath(sl->getPath()));
    }
    m_scene->save(fp);
    return context()->thisObject();
  } catch (...) {
    return context()->throwError(
        tr("Exception writing %1").arg(fpArg.toString()));
  }
}

QScriptValue Scene::getLevels() const {
  QScriptValue result = engine()->newArray();
  qint32 index        = 0;
  std::vector<TXshLevel *> levels;
  m_scene->getLevelSet()->listLevels(levels);
  for (std::vector<TXshLevel *>::iterator it = levels.begin();
       it != levels.end(); ++it) {
    TXshSimpleLevel *sl = (*it)->getSimpleLevel();
    if (sl) {
      Level *level = new Level(sl);
      result.setProperty(index++, create(engine(), level));
    }
  }
  return result;
}

QScriptValue Scene::getLevel(const QString &name) const {
  TXshLevel *xl       = m_scene->getLevelSet()->getLevel(name.toStdWString());
  TXshSimpleLevel *sl = xl ? xl->getSimpleLevel() : 0;
  if (sl) {
    Level *level = new Level(sl);
    return create(engine(), level);
  } else
    return QScriptValue();
}

QScriptValue Scene::newLevel(const QString &levelTypeStr,
                             const QString &levelName) const {
  int levelType = NO_XSHLEVEL;
  if (levelTypeStr == "Vector")
    levelType = PLI_XSHLEVEL;
  else if (levelTypeStr == "ToonzRaster")
    levelType = TZP_XSHLEVEL;
  else if (levelTypeStr == "Raster")
    levelType = OVL_XSHLEVEL;
  if (levelType == NO_XSHLEVEL)
    return context()->throwError(
        tr("Bad level type (%1): must be Vector,Raster or ToonzRaster")
            .arg(levelTypeStr));

  if (m_scene->getLevelSet()->hasLevel(levelName.toStdWString()))
    return context()->throwError(
        tr("Can't add the level: name(%1) is already used").arg(levelName));

  TXshLevel *xl = m_scene->createNewLevel(levelType, levelName.toStdWString());
  xl->getSimpleLevel()->setDirtyFlag(true);
  return create(engine(), new Level(xl->getSimpleLevel()));
}

QScriptValue Scene::loadLevel(const QString &levelName,
                              const QScriptValue &fpArg) const {
  if (m_scene->getLevelSet()->hasLevel(levelName.toStdWString()))
    return context()->throwError(
        tr("Can't add the level: name(%1) is already used").arg(levelName));
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), fpArg, fp);
  if (err.isError()) return err;
  TFileType::Type type = TFileType::getInfo(fp);
  if ((type & TFileType::VIEWABLE) == 0)
    return context()->throwError(
        tr("Can't load this kind of file as a level : %1")
            .arg(fpArg.toString()));
  TXshLevel *xl = m_scene->loadLevel(fp);
  if (!xl || !xl->getSimpleLevel())
    return context()->throwError(
        tr("Could not load level %1").arg(fpArg.toString()));
  return create(engine(), new Level(xl->getSimpleLevel()));
}

QString Scene::doSetCell(int row, int col, const QScriptValue &levelArg,
                         const QScriptValue &fidArg) {
  if (row < 0 || col < 0) {
    return "Bad row/col values";
  }

  QString err;
  TXshCell cell;
  cell.m_frameId = Level::getFid(fidArg, err);
  if (err != "") return err;
  Level *level = qscriptvalue_cast<Level *>(levelArg);
  if (level) {
    TXshSimpleLevel *sl = level->getSimpleLevel();
    TXshLevel *xl       = m_scene->getLevelSet()->getLevel(sl->getName());
    if (!xl || xl->getSimpleLevel() != sl) {
      return tr("Level is not included in the scene : %1")
          .arg(levelArg.toString());
    }
    cell.m_level = sl;
  } else {
    if (!levelArg.isString())
      return tr("%1 : Expected a Level instance or a level name")
          .arg(levelArg.toString());
    QString levelName = levelArg.toString();
    TXshLevel *xl = m_scene->getLevelSet()->getLevel(levelName.toStdWString());
    if (!xl)
      return tr("Level '%1' is not included in the scene").arg(levelName);
    cell.m_level = xl;
  }
  m_scene->getXsheet()->setCell(row, col, cell);
  return "";
}

QScriptValue Scene::setCell(int row, int col, const QScriptValue &level,
                            const QScriptValue &fid) {
  QString err = doSetCell(row, col, level, fid);
  if (err != "") return context()->throwError(err);
  return context()->thisObject();
}

QScriptValue Scene::setCell(int row, int col, const QScriptValue &cellArg) {
  if (cellArg.isUndefined()) {
    if (row >= 0 && col >= 0)
      m_scene->getXsheet()->setCell(row, col, TXshCell());
  } else {
    if (!cellArg.isObject() || cellArg.property("level").isUndefined() ||
        cellArg.property("fid").isUndefined())
      return context()->throwError(
          "Third argument should be an object with attributes 'level' and "
          "'fid'");
    QScriptValue levelArg = cellArg.property("level");
    QScriptValue fidArg   = cellArg.property("fid");
    QString err           = doSetCell(row, col, levelArg, fidArg);
    if (err != "") return context()->throwError(err);
  }
  return context()->thisObject();
}

QScriptValue Scene::getCell(int row, int col) {
  TXshCell cell       = m_scene->getXsheet()->getCell(row, col);
  TXshSimpleLevel *sl = cell.getSimpleLevel();
  if (sl) {
    QScriptValue level = create(engine(), new Level(sl));
    QScriptValue fid;
    if (cell.m_frameId.getLetter().isEmpty())
      fid = cell.m_frameId.getNumber();
    else
      fid = QString::fromStdString(cell.m_frameId.expand());
    QScriptValue result = engine()->newObject();
    result.setProperty("level", level);
    result.setProperty("fid", fid);
    return result;
  } else {
    return QScriptValue();
  }
}

QScriptValue Scene::insertColumn(int col) {
  m_scene->getXsheet()->insertColumn(col);
  return context()->thisObject();
}

QScriptValue Scene::deleteColumn(int col) {
  m_scene->getXsheet()->removeColumn(col);
  return context()->thisObject();
}

//===========================================================================
// Fork additions: camera / output / render / stage objects
//===========================================================================

namespace {

bool parseStageObjectId(const QScriptValue &v, TStageObjectId &id) {
  if (v.isNumber()) {
    id = TStageObjectId::ColumnId(v.toInt32());
    return v.toInt32() >= 0;
  }
  QString s = v.toString().toLower().trimmed();
  if (s == "camera") {
    id = TStageObjectId::CameraId(0);
    return true;
  }
  if (s == "table") {
    id = TStageObjectId::TableId;
    return true;
  }
  QString num = s;
  num.remove(QRegExp("[a-z]"));
  bool ok = false;
  int n   = num.toInt(&ok);
  if (!ok) return false;
  if (s.startsWith("peg")) {
    if (n < 1) return false;
    id = TStageObjectId::PegbarId(n - 1);
    return true;
  }
  if (s.startsWith("col")) {
    if (n < 1) return false;
    id = TStageObjectId::ColumnId(n - 1);
    return true;
  }
  return false;
}

bool parseChannel(const QString &name, TStageObject::Channel &ch) {
  QString n = name.toLower();
  if (n == "x")
    ch = TStageObject::T_X;
  else if (n == "y")
    ch = TStageObject::T_Y;
  else if (n == "z")
    ch = TStageObject::T_Z;
  else if (n == "so")
    ch = TStageObject::T_SO;
  else if (n == "angle" || n == "rotation")
    ch = TStageObject::T_Angle;
  else if (n == "scale")
    ch = TStageObject::T_Scale;
  else if (n == "scalex" || n == "sx")
    ch = TStageObject::T_ScaleX;
  else if (n == "scaley" || n == "sy")
    ch = TStageObject::T_ScaleY;
  else if (n == "shearx")
    ch = TStageObject::T_ShearX;
  else if (n == "sheary")
    ch = TStageObject::T_ShearY;
  else if (n == "path")
    ch = TStageObject::T_Path;
  else
    return false;
  return true;
}

class SyncRenderListener final : public MovieRenderer::Listener {
public:
  QEventLoop *m_loop;
  int m_done = 0, m_failed = 0;
  QStringList m_errors;
  bool onFrameCompleted(int frame) override {
    ++m_done;
    return true;
  }
  bool onFrameFailed(int frame, TException &e) override {
    ++m_failed;
    m_errors << QString("frame %1: %2")
                    .arg(frame)
                    .arg(QString::fromStdWString(e.getMessage()));
    return true;
  }
  void onSequenceCompleted(const TFilePath &fp) override {
    QMetaObject::invokeMethod(m_loop, "quit", Qt::QueuedConnection);
  }
};

}  // namespace

double Scene::getFps() const {
  return m_scene->getProperties()->getOutputProperties()->getFrameRate();
}

void Scene::setFps(double fps) {
  if (fps <= 0) return;
  m_scene->getProperties()->getOutputProperties()->setFrameRate(fps);
  m_scene->getProperties()->getPreviewProperties()->setFrameRate(fps);
}

QScriptValue Scene::setCamera(int width, int height, double dpi) {
  if (width <= 0 || height <= 0)
    return context()->throwError(tr("Bad camera resolution"));
  TCamera *cam = m_scene->getCurrentCamera();
  if (dpi <= 0) dpi = cam->getDpi().x;
  if (dpi <= 0) dpi = Stage::standardDpi;
  cam->setRes(TDimension(width, height));
  cam->setSize(TDimensionD(width / dpi, height / dpi));
  // keep the other cameras (e.g. preview) consistent
  TCamera *outCam =
      m_scene->getXsheet()->getStageObject(TStageObjectId::CameraId(0))
          ->getCamera();
  if (outCam && outCam != cam) {
    outCam->setRes(TDimension(width, height));
    outCam->setSize(TDimensionD(width / dpi, height / dpi));
  }
  return context()->thisObject();
}

QScriptValue Scene::getCamera() {
  TCamera *cam     = m_scene->getCurrentCamera();
  QScriptValue obj = engine()->newObject();
  obj.setProperty("width", cam->getRes().lx);
  obj.setProperty("height", cam->getRes().ly);
  obj.setProperty("dpi", cam->getDpi().x);
  obj.setProperty("widthInch", cam->getSize().lx);
  obj.setProperty("heightInch", cam->getSize().ly);
  return obj;
}

QScriptValue Scene::setBgColor(const QScriptValue &r, const QScriptValue &g,
                               const QScriptValue &b, const QScriptValue &a) {
  TPixel32 c;
  QString err;
  if (!parseColorArgs(r, g, b, a, c, err)) return context()->throwError(err);
  m_scene->getProperties()->setBgColor(c);
  return context()->thisObject();
}

QScriptValue Scene::setOutput(const QScriptValue &pathArg,
                              const QScriptValue &opt) {
  TOutputProperties *out = m_scene->getProperties()->getOutputProperties();
  if (pathArg.isValid() && !pathArg.isUndefined() && !pathArg.isNull()) {
    TFilePath fp;
    QScriptValue err = checkFilePath(context(), pathArg, fp);
    if (err.isError()) return err;
    out->setPath(fp);
  }
  if (opt.isObject()) {
    int r0, r1, step;
    out->getRange(r0, r1, step);
    if (opt.property("from").isNumber()) r0 = opt.property("from").toInt32();
    if (opt.property("to").isNumber()) r1 = opt.property("to").toInt32();
    if (opt.property("step").isNumber()) step = opt.property("step").toInt32();
    if (r0 == 0 && r1 == -1) {
    } else if (r1 < r0)
      return context()->throwError(tr("Bad output range"));
    out->setRange(r0, r1, std::max(1, step));
    if (opt.property("fps").isNumber()) setFps(opt.property("fps").toNumber());
    if (opt.property("shrink").isNumber()) {
      TRenderSettings rs = out->getRenderSettings();
      rs.m_shrinkX = rs.m_shrinkY =
          std::max(1, opt.property("shrink").toInt32());
      out->setRenderSettings(rs);
    }
  }
  return context()->thisObject();
}

QScriptValue Scene::getOutput() {
  TOutputProperties *out = m_scene->getProperties()->getOutputProperties();
  int r0, r1, step;
  out->getRange(r0, r1, step);
  QScriptValue obj = engine()->newObject();
  obj.setProperty("path", out->getPath().getQString());
  obj.setProperty("from", r0);
  obj.setProperty("to", r1);
  obj.setProperty("step", step);
  obj.setProperty("fps", out->getFrameRate());
  obj.setProperty("format", QString::fromStdString(out->getPath().getType()));
  return obj;
}

QScriptValue Scene::render(const QScriptValue &pathArg,
                           const QScriptValue &opt) {
  if (pathArg.isValid() && !pathArg.isUndefined() && !pathArg.isNull()) {
    QScriptValue r = setOutput(pathArg, opt);
    if (r.isError()) return r;
  } else if (opt.isObject()) {
    QScriptValue r = setOutput(QScriptValue(), opt);
    if (r.isError()) return r;
  }
  TOutputProperties *out = m_scene->getProperties()->getOutputProperties();
  TFilePath fp           = out->getPath();
  if (fp == TFilePath()) fp = TFilePath("+outputs") + "$scenename.png";
  if (fp.getName() == "")
    fp = (fp.getParentDir() + m_scene->getSceneName()).withType(fp.getType());
  fp = m_scene->decodeFilePath(fp);
  if (!fp.isAbsolute())
    fp = TFilePath(QFileInfo(fp.getQString()).absoluteFilePath());

  int frameCount = m_scene->getFrameCount();
  if (frameCount <= 0) return context()->throwError(tr("The scene is empty"));
  int r0, r1, step;
  out->getRange(r0, r1, step);
  if (r0 == 0 && r1 == -1) r0 = 0, r1 = frameCount - 1;
  r0 = std::max(0, r0);
  r1 = std::min(frameCount - 1, r1);
  if (r1 < r0) return context()->throwError(tr("Empty render range"));
  step = std::max(1, step);

  TSystem::touchParentDir(fp);
  TRenderSettings rs = out->getRenderSettings();
  int shrink         = std::max(1, rs.m_shrinkX);
  int threads        = 1;
  if (opt.isObject() && opt.property("threads").isNumber())
    threads = std::max(1, opt.property("threads").toInt32());
  TPointD dpi = m_scene->getCurrentCamera()->getDpi();

  QEventLoop loop;
  SyncRenderListener listener;
  listener.m_loop = &loop;
  int queued      = 0;
  {
    MovieRenderer renderer(m_scene, fp, threads, false);
    renderer.setRenderSettings(rs);
    renderer.setDpi(dpi.x, dpi.y);
    renderer.enablePrecomputing(true);
    renderer.addListener(&listener);
    for (int r = r0; r <= r1; r += step, ++queued) {
      TFxPair fx;
      fx.m_frameA = (TRasterFxP)buildSceneFx(m_scene, m_scene->getXsheet(), r,
                                             out->getWhichLevels(), shrink,
                                             false);
      renderer.addFrame(r, fx);
    }
    renderer.start();
    loop.exec();
  }
  if (listener.m_failed > 0)
    return context()->throwError(tr("Render failed: %1")
                                     .arg(listener.m_errors.join("; ")));
  return listener.m_done;
}

QScriptValue Scene::setKeyframe(const QScriptValue &target, int frame,
                                const QScriptValue &values,
                                const QString &interpolation) {
  TStageObjectId id;
  if (!parseStageObjectId(target, id))
    return context()->throwError(
        tr("Bad stage object '%1' (use a column index, 'peg1', 'camera', "
           "'table')")
            .arg(target.toString()));
  if (!values.isObject())
    return context()->throwError(tr("setKeyframe: values must be an object"));
  if (frame < 0) return context()->throwError(tr("Bad frame %1").arg(frame));
  TDoubleKeyframe::Type type = TDoubleKeyframe::Linear;
  QString it                 = interpolation.toLower();
  if (it == "speedinout")
    type = TDoubleKeyframe::SpeedInOut;
  else if (it == "easeinout" || it == "ease")
    type = TDoubleKeyframe::EaseInOut;
  else if (it == "constant")
    type = TDoubleKeyframe::Constant;
  else if (!it.isEmpty() && it != "linear")
    return context()->throwError(tr("Bad interpolation '%1'").arg(it));

  TXsheet *xsh       = m_scene->getXsheet();
  TStageObject *pegb = xsh->getStageObject(id);
  if (!pegb) return context()->throwError(tr("No such stage object"));
  double dpi = m_scene->getCurrentCamera()->getDpi().x;
  if (dpi <= 0) dpi = Stage::standardDpi;

  QScriptValueIterator iter(values);
  int count = 0;
  while (iter.hasNext()) {
    iter.next();
    QString name = iter.name();
    double v     = iter.value().toNumber();
    if (!iter.value().isNumber())
      return context()->throwError(tr("Value of '%1' is not a number").arg(name));
    TStageObject::Channel ch;
    if (name.toLower() == "xpx") {
      ch = TStageObject::T_X;
      v /= dpi;
    } else if (name.toLower() == "ypx") {
      ch = TStageObject::T_Y;
      v /= dpi;
    } else if (!parseChannel(name, ch))
      return context()->throwError(tr("Unknown channel '%1'").arg(name));
    TDoubleParam *param = pegb->getParam(ch);
    param->setValue(frame, v);
    int k = param->getClosestKeyframe(frame);
    if (k >= 0) {
      TDoubleKeyframe kf = param->getKeyframe(k);
      if (kf.m_frame == frame && kf.m_type != type) {
        kf.m_type = type;
        param->setKeyframe(k, kf);
      }
    }
    ++count;
  }
  pegb->invalidate();
  return count;
}

QScriptValue Scene::getValue(const QScriptValue &target, const QString &channel,
                             double frame) {
  TStageObjectId id;
  if (!parseStageObjectId(target, id))
    return context()->throwError(tr("Bad stage object '%1'").arg(target.toString()));
  TStageObject::Channel ch;
  if (!parseChannel(channel, ch))
    return context()->throwError(tr("Unknown channel '%1'").arg(channel));
  double v = m_scene->getXsheet()->getStageObject(id)->getParam(ch, frame);
  return v;
}

QScriptValue Scene::setParent(const QScriptValue &target,
                              const QScriptValue &parent) {
  TStageObjectId id, pid;
  if (!parseStageObjectId(target, id) || !parseStageObjectId(parent, pid))
    return context()->throwError(tr("Bad stage object id"));
  m_scene->getXsheet()->setStageObjectParent(id, pid);
  return context()->thisObject();
}

QScriptValue Scene::setColumnOpacity(int col, int opacity) {
  TXshColumn *column = m_scene->getXsheet()->getColumn(col);
  if (!column) return context()->throwError(tr("Column %1 is empty").arg(col));
  column->setOpacity((UCHAR)std::max(0, std::min(255, opacity)));
  return context()->thisObject();
}

QScriptValue Scene::setColumnName(int col, const QString &name) {
  m_scene->getXsheet()
      ->getStageObject(TStageObjectId::ColumnId(col))
      ->setName(name.toStdString());
  return context()->thisObject();
}

QScriptValue Scene::setCells(int row, int col, const QScriptValue &level,
                             const QScriptValue &fids) {
  if (fids.isArray()) {
    int n = fids.property("length").toInt32();
    for (int i = 0; i < n; ++i) {
      QString err = doSetCell(row + i, col, level, fids.property(i));
      if (err != "") return context()->throwError(err);
    }
  } else {
    return context()->throwError(tr("setCells: fids must be an array"));
  }
  return context()->thisObject();
}

}  // namespace TScriptBinding
