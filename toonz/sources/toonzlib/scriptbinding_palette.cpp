#include "toonz/scriptbinding_palette.h"
#include "toonz/scriptbinding_files.h"

#include "tcolorstyles.h"
#include "tsimplecolorstyles.h"
#include "tstream.h"
#include "tsystem.h"
#include "tlevel_io.h"

#include <QColor>

namespace TScriptBinding {

namespace {
int clampByte(double v) { return std::max(0, std::min(255, (int)(v + 0.5))); }
}  // namespace

bool parseColorArgs(const QScriptValue &r, const QScriptValue &g,
                    const QScriptValue &b, const QScriptValue &a,
                    TPixel32 &out, QString &err) {
  if (r.isString()) {
    QColor c(r.toString());
    if (!c.isValid()) {
      err = QObject::tr("%1 is not a valid color").arg(r.toString());
      return false;
    }
    out = TPixel32(c.red(), c.green(), c.blue(), c.alpha());
    return true;
  }
  if (r.isArray()) {
    out = TPixel32(clampByte(r.property(0).toNumber()),
                   clampByte(r.property(1).toNumber()),
                   clampByte(r.property(2).toNumber()),
                   r.property("length").toInt32() > 3
                       ? clampByte(r.property(3).toNumber())
                       : 255);
    return true;
  }
  if (r.isObject()) {
    QScriptValue av = r.property("a");
    out = TPixel32(clampByte(r.property("r").toNumber()),
                   clampByte(r.property("g").toNumber()),
                   clampByte(r.property("b").toNumber()),
                   av.isNumber() ? clampByte(av.toNumber()) : 255);
    return true;
  }
  if (!r.isNumber() || !g.isNumber() || !b.isNumber()) {
    err = QObject::tr(
        "expected a colour: (r,g,b[,a]) 0-255, [r,g,b,a], {r,g,b,a} or a "
        "colour name");
    return false;
  }
  out = TPixel32(clampByte(r.toNumber()), clampByte(g.toNumber()),
                 clampByte(b.toNumber()),
                 a.isNumber() ? clampByte(a.toNumber()) : 255);
  return true;
}

Palette::Palette() : m_palette(new TPalette()) {}
Palette::Palette(TPalette *palette)
    : m_palette(palette ? palette : new TPalette()) {}
Palette::~Palette() {}

QScriptValue Palette::ctor(QScriptContext *context, QScriptEngine *engine) {
  QScriptValue obj = create(engine, new Palette());
  if (context->argumentCount() == 1)
    return obj.property("load").call(obj, context->argumentsObject());
  return obj;
}

QScriptValue Palette::toString() {
  return QString("Palette(%1 styles)").arg(getStyleCount());
}

int Palette::getStyleCount() const { return m_palette->getStyleCount(); }

QString Palette::getName() const {
  return QString::fromStdWString(m_palette->getPaletteName());
}

void Palette::setName(const QString &name) {
  m_palette->setPaletteName(name.toStdWString());
}

QScriptValue Palette::addColor(const QScriptValue &r, const QScriptValue &g,
                               const QScriptValue &b, const QScriptValue &a) {
  TPixel32 c;
  QString err;
  if (!parseColorArgs(r, g, b, a, c, err)) return context()->throwError(err);
  TPalette::Page *page = m_palette->getPage(0);
  if (!page) page = m_palette->addPage(L"colors");
  int index = page->addStyle(c);
  return page->getStyleId(index);
}

QScriptValue Palette::findOrAddColor(const QScriptValue &r,
                                     const QScriptValue &g,
                                     const QScriptValue &b,
                                     const QScriptValue &a) {
  TPixel32 c;
  QString err;
  if (!parseColorArgs(r, g, b, a, c, err)) return context()->throwError(err);
  return findOrAddStyle(m_palette.getPointer(), c);
}

QScriptValue Palette::setColor(int styleId, const QScriptValue &r,
                               const QScriptValue &g, const QScriptValue &b,
                               const QScriptValue &a) {
  TPixel32 c;
  QString err;
  if (!parseColorArgs(r, g, b, a, c, err)) return context()->throwError(err);
  if (styleId < 0 || styleId >= m_palette->getStyleCount())
    return context()->throwError(tr("Bad style id %1").arg(styleId));
  m_palette->setStyle(styleId, c);
  return context()->thisObject();
}

QScriptValue Palette::getColor(int styleId) {
  if (styleId < 0 || styleId >= m_palette->getStyleCount())
    return context()->throwError(tr("Bad style id %1").arg(styleId));
  TPixel32 c       = m_palette->getStyle(styleId)->getMainColor();
  QScriptValue obj = engine()->newObject();
  obj.setProperty("r", c.r);
  obj.setProperty("g", c.g);
  obj.setProperty("b", c.b);
  obj.setProperty("a", c.m);
  return obj;
}

QScriptValue Palette::load(const QScriptValue &fpArg) {
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), fpArg, fp);
  if (err.isError()) return err;
  try {
    TPalette *p = 0;
    if (fp.getType() == "tpl") {
      TPersist *pers = 0;
      TIStream is(fp);
      is >> pers;
      p = dynamic_cast<TPalette *>(pers);
    } else if (fp.getType() == "pli") {
      TLevelReaderP lr(fp);
      TLevelP level = lr->loadInfo();
      if (level && level->getPalette()) p = level->getPalette()->clone();
    }
    if (!p)
      return context()->throwError(
          tr("Can't load palette %1").arg(fpArg.toString()));
    m_palette = p;
    return context()->thisObject();
  } catch (...) {
    return context()->throwError(
        tr("Exception loading palette %1").arg(fpArg.toString()));
  }
}

QScriptValue Palette::save(const QScriptValue &fpArg) {
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), fpArg, fp);
  if (err.isError()) return err;
  if (fp.getType() != "tpl")
    return context()->throwError(tr("Palettes must be saved as .tpl"));
  try {
    TSystem::touchParentDir(fp);
    TOStream os(fp);
    os << (TPersist *)m_palette.getPointer();
    return context()->thisObject();
  } catch (...) {
    return context()->throwError(
        tr("Exception writing palette %1").arg(fpArg.toString()));
  }
}

QScriptValue Palette::clone() {
  return create(engine(), new Palette(m_palette->clone()));
}

int findOrAddStyle(TPalette *palette, const TPixel32 &c) {
  for (int i = 1; i < palette->getStyleCount(); ++i) {
    TColorStyle *cs = palette->getStyle(i);
    if (cs && palette->getStylePage(i) &&
        dynamic_cast<TSolidColorStyle *>(cs) && cs->getMainColor() == c)
      return i;
  }
  TPalette::Page *page = palette->getPage(0);
  if (!page) page = palette->addPage(L"colors");
  return page->getStyleId(page->addStyle(c));
}

QScriptValue checkPalette(QScriptContext *context, const QScriptValue &value,
                          Palette *&palette) {
  palette = qscriptvalue_cast<Palette *>(value);
  if (!palette)
    return context->throwError(
        QObject::tr("Bad argument (%1): should be a Palette")
            .arg(value.toString()));
  return QScriptValue();
}

}  // namespace TScriptBinding
