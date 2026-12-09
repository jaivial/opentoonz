#pragma once

#ifndef SCRIPTBINDING_PALETTE_H
#define SCRIPTBINDING_PALETTE_H

#include "toonz/scriptbinding.h"
#include "tpalette.h"

namespace TScriptBinding {

//! Script wrapper of a TPalette (shared, reference counted).
class DVAPI Palette final : public Wrapper {
  Q_OBJECT
  TPaletteP m_palette;

public:
  Palette();
  explicit Palette(TPalette *palette);
  ~Palette();

  WRAPPER_STD_METHODS(Palette)
  Q_INVOKABLE QScriptValue toString();

  Q_PROPERTY(int styleCount READ getStyleCount)
  int getStyleCount() const;

  Q_PROPERTY(QString name READ getName WRITE setName)
  QString getName() const;
  void setName(const QString &name);

  //! adds a solid colour style (components 0-255, alpha optional) and returns
  //! its style id. r may also be a colour name/"#rrggbb" string.
  Q_INVOKABLE QScriptValue addColor(const QScriptValue &r,
                                    const QScriptValue &g = QScriptValue(),
                                    const QScriptValue &b = QScriptValue(),
                                    const QScriptValue &a = QScriptValue());
  Q_INVOKABLE QScriptValue setColor(int styleId, const QScriptValue &r,
                                    const QScriptValue &g = QScriptValue(),
                                    const QScriptValue &b = QScriptValue(),
                                    const QScriptValue &a = QScriptValue());
  //! returns {r,g,b,a} of a style (main colour)
  Q_INVOKABLE QScriptValue getColor(int styleId);
  //! returns the id of a style with exactly this colour, adding one if needed
  Q_INVOKABLE QScriptValue findOrAddColor(const QScriptValue &r,
                                          const QScriptValue &g = QScriptValue(),
                                          const QScriptValue &b = QScriptValue(),
                                          const QScriptValue &a = QScriptValue());
  Q_INVOKABLE QScriptValue load(const QScriptValue &fp);
  Q_INVOKABLE QScriptValue save(const QScriptValue &fp);
  Q_INVOKABLE QScriptValue clone();

  TPalette *getPalette() const { return m_palette.getPointer(); }
  void setPalette(TPalette *p) { m_palette = p; }
};

//! parses (r,g,b,a) / ("name") / ({r,g,b,a}) script arguments
bool parseColorArgs(const QScriptValue &r, const QScriptValue &g,
                    const QScriptValue &b, const QScriptValue &a,
                    TPixel32 &out, QString &err);

//! id of a solid style with exactly this colour, added to page 0 if missing
int findOrAddStyle(TPalette *palette, const TPixel32 &color);

QScriptValue checkPalette(QScriptContext *context, const QScriptValue &value,
                          Palette *&palette);

}  // namespace TScriptBinding

Q_DECLARE_METATYPE(TScriptBinding::Palette *)

#endif
