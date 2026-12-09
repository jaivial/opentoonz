#pragma once

#ifndef SCRIPTBINDING_SCENE_H
#define SCRIPTBINDING_SCENE_H

#include "toonz/scriptbinding.h"

namespace TScriptBinding {

class DVAPI Scene final : public Wrapper {
  Q_OBJECT
  ToonzScene *m_scene;

public:
  Scene();
  ~Scene();

  WRAPPER_STD_METHODS(Scene)
  Q_INVOKABLE QScriptValue toString();

  Q_PROPERTY(int frameCount READ getFrameCount)
  Q_PROPERTY(int columnCount READ getColumnCount)
  int getFrameCount();
  int getColumnCount();

  Q_INVOKABLE QScriptValue load(const QScriptValue &fpArg);
  Q_INVOKABLE QScriptValue save(const QScriptValue &fpArg);

  QString doSetCell(int row, int col, const QScriptValue &level,
                    const QScriptValue &fid);
  Q_INVOKABLE QScriptValue setCell(int row, int col, const QScriptValue &level,
                                   const QScriptValue &fid);
  Q_INVOKABLE QScriptValue setCell(int row, int col, const QScriptValue &cell);
  Q_INVOKABLE QScriptValue getCell(int row, int col);

  Q_INVOKABLE QScriptValue insertColumn(int col);
  Q_INVOKABLE QScriptValue deleteColumn(int col);

  Q_INVOKABLE QScriptValue getLevels() const;
  Q_INVOKABLE QScriptValue getLevel(const QString &name) const;
  Q_INVOKABLE QScriptValue newLevel(const QString &type,
                                    const QString &name) const;
  Q_INVOKABLE QScriptValue loadLevel(const QString &name,
                                     const QScriptValue &path) const;

  // --- camera / output (fork additions) ---
  Q_PROPERTY(double fps READ getFps WRITE setFps)
  double getFps() const;
  void setFps(double fps);

  //! setCamera(width, height[, dpi]) : camera resolution in pixels; the
  //! camera size in inches is width/dpi x height/dpi (dpi defaults to the
  //! current camera dpi)
  Q_INVOKABLE QScriptValue setCamera(int width, int height, double dpi = 0);
  //! {width, height, dpi, widthInch, heightInch}
  Q_INVOKABLE QScriptValue getCamera();
  Q_INVOKABLE QScriptValue setBgColor(const QScriptValue &r,
                                      const QScriptValue &g = QScriptValue(),
                                      const QScriptValue &b = QScriptValue(),
                                      const QScriptValue &a = QScriptValue());
  //! setOutput(path[, {from, to, step, shrink, threads}]) - frames 0-based
  Q_INVOKABLE QScriptValue setOutput(const QScriptValue &path,
                                     const QScriptValue &options =
                                         QScriptValue());
  //! {path, from, to, step, fps, format}
  Q_INVOKABLE QScriptValue getOutput();

  //! renders the scene with the output settings (or the given path/options)
  //! synchronously; returns the number of rendered frames
  Q_INVOKABLE QScriptValue render(const QScriptValue &path = QScriptValue(),
                                  const QScriptValue &options =
                                      QScriptValue());

  // --- stage objects / animation (fork additions) ---
  //! target: column index (0-based), "col3", "peg1"/"pegbar1", "camera",
  //! "table". values: {x, y (inch), xpx, ypx (camera pixels), angle (deg),
  //! scale, scaleX, scaleY (1 = 100%), shearX, shearY, z, so}; frame 0-based.
  //! interpolation: "linear" (default), "speedinout", "easeinout",
  //! "constant"
  Q_INVOKABLE QScriptValue setKeyframe(const QScriptValue &target, int frame,
                                       const QScriptValue &values,
                                       const QString &interpolation =
                                           QString());
  Q_INVOKABLE QScriptValue getValue(const QScriptValue &target,
                                    const QString &channel, double frame);
  //! parents a column/pegbar to another stage object (pegbar, table...)
  Q_INVOKABLE QScriptValue setParent(const QScriptValue &target,
                                     const QScriptValue &parent);
  //! column opacity 0-255 (static: OpenToonz has no animatable opacity
  //! channel on stage objects)
  Q_INVOKABLE QScriptValue setColumnOpacity(int col, int opacity);
  Q_INVOKABLE QScriptValue setColumnName(int col, const QString &name);
  //! fills rows [row, row+count) of column col with level frame fid
  Q_INVOKABLE QScriptValue setCells(int row, int col, const QScriptValue &level,
                                    const QScriptValue &fids);

  ToonzScene *getToonzScene() const { return m_scene; }
};

}  // namespace TScriptBinding

Q_DECLARE_METATYPE(TScriptBinding::Scene *)

#endif
