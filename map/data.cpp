#include "data.h"
#include "earcut.hpp"
#include <gdal_priv.h>
#include <ogrsf_frmts.h>

namespace {
using Geo = std::unique_ptr<OGRGeometry>;
void require(bool ok, QString message) {
  if (!ok)
    throw message + " " + QString::fromUtf8(CPLGetLastErrorMsg());
}
OGRSpatialReference epsg(int n) {
  OGRSpatialReference s;
  require(s.importFromEPSG(n) == OGRERR_NONE,
          "无法读取 EPSG 定义，请检查 share/proj/proj.db");
  return s;
}
QPointF convert(const Transform &t, QPointF p) {
  require(t->Transform(1, &p.rx(), &p.ry()), "投影失败");
  return p;
}
} // namespace
Transform conversion(OGRSpatialReference from, OGRSpatialReference to) {
  from.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
  to.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
  Transform t(OGRCreateCoordinateTransformation(&from, &to),
              OCTDestroyCoordinateTransformation);
  require(bool(t), "无法建立坐标转换");
  return t;
}
Projection::Projection()
    : forward(conversion(epsg(4326), epsg(3413))),
      reverse(conversion(epsg(3413), epsg(4326))),
      radius(-polar({-45, rim}).y()), coverage(-polar({-45, polarSouth}).y()) {}
QPointF Projection::polar(QPointF p) const { return convert(forward, p); }
QPointF Projection::geographic(QPointF p) const { return convert(reverse, p); }

namespace {
template <class F> void parts(OGRGeometry *g, F f) {
  if (!g || g->IsEmpty())
    return;
  if (auto c = dynamic_cast<OGRGeometryCollection *>(g)) {
    for (auto sub : *c)
      parts(sub, f);
  } else
    f(g);
}
OGRPolygon box(double left, double bottom, double right) {
  OGRLinearRing r;
  r.addPoint(left, bottom);
  r.addPoint(right, bottom);
  r.addPoint(right, 90);
  r.addPoint(left, 90);
  r.closeRings();
  OGRPolygon p;
  p.addRing(&r);
  return p;
}
void unwrap(OGRPolygon &p) {
  double ref = 0;
  for (auto ring : p) {
    double last = ring->getX(0);
    if (ring != p.getExteriorRing())
      last += 360 * round((ref - last) / 360);
    int n = 0;
    for (int i = 0; i < ring->getNumPoints(); ++i) {
      double x = ring->getX(i), y = ring->getY(i);
      require(std::isfinite(x) && abs(x) < 1000 && abs(y) <= 90.00001,
              "坐标超出范围，请检查源 CRS");
      // Antarctica closes along the pole across the entire longitude range.
      if (i == 0 || abs(y) < 89.999999 || abs(ring->getY(n - 1)) < 89.999999)
        x += 360 * round((last - x) / 360);
      if (n && last == x && ring->getY(n - 1) == y)
        continue;
      ring->setPoint(n++, x, y);
      last = x;
    }
    ring->setNumPoints(n);
    if (ring == p.getExteriorRing())
      ref = ring->getX(0);
  }
  p.closeRings();
}
void fill(OGRPolygon &p, Mesh &m) {
  std::vector<std::vector<Point>> rings;
  size_t start = m.points.size();
  for (auto r : p) {
    if (r->getNumPoints() < 4 || r->get_Area() == 0) {
      if (r == p.getExteriorRing())
        return;
      continue;
    }
    auto &v = rings.emplace_back();
    for (int i = 0; i + 1 < r->getNumPoints(); ++i)
      v.push_back({r->getX(i), r->getY(i)});
    m.points.insert(m.points.end(), v.begin(), v.end());
  }
  auto indices = mapbox::earcut<unsigned>(rings);
  require(!indices.empty(), "面三角化失败");
  for (unsigned index : indices)
    m.indices.push_back(unsigned(start) + index);
}
struct Builder {
  Atlas &a;
  Projection proj;
  Layer target = Land;
  std::shared_ptr<borelis::Regions> regions =
      std::make_shared<borelis::Regions>();
  int sourceId = 0;
  void retain(OGRPolygon &poly) {
    using namespace borelis;
    Surface surface{target == Land   ? Zone::Land
                    : target == Pack ? Zone::Pack
                                     : Zone::Marginal,
                    sourceId,
                    {}};
    for (auto r : poly) {
      auto &v = surface.rings.emplaceBack();
      v.reserve(r->getNumPoints());
      for (int i = 0; i < r->getNumPoints(); ++i)
        v.append({r->getX(i), r->getY(i)});
    }
    regions->add(std::move(surface));
  }
  OGRPolygon north = box(-180, polarSouth - .25, 180);
  void stroke(OGRLineString &r, Layer lineLayer = Coast) {
    for (int i = 1; i < r.getNumPoints(); ++i) {
      double x = r.getX(i - 1) - meridian, y = r.getY(i - 1),
             u = r.getX(i) - meridian, v = r.getY(i);
      if (abs(y) == 90 && y == v)
        continue;
      u += 360 * round((x - u) / 360);
      if (x == u && abs(std::remainder(x, 360.)) == 180)
        continue;
      for (int k = int(floor((std::min(x, u) + 180) / 360));
           k <= int(floor((std::max(x, u) + 180) / 360)); ++k) {
        double lo = -180 + k * 360, hi = lo + 360;
        auto clipped = [&](double t, double lat) {
          double lon = std::clamp(t, lo, hi);
          return Point{lon - k * 360,
                       t == lon ? lat : y + (lon - x) * (v - y) / (u - x)};
        };
        auto b = clipped(x, y), e = clipped(u, v);
        if (b != e)
          a.views[1][lineLayer].line(b, e);
      }
      if (std::max(y, v) < polarSouth - .25)
        continue;
      if (y < polarSouth - .25) {
        x += (u - x) * (polarSouth - .25 - y) / (v - y);
        y = polarSouth - .25;
      }
      if (v < polarSouth - .25) {
        u += (x - u) * (polarSouth - .25 - v) / (y - v);
        v = polarSouth - .25;
      }
      int n = std::max(1, int(ceil(std::hypot(x - u, y - v) / .1)));
      auto at = [&](double t) {
        auto q = proj.polar({meridian + x + t * (u - x), y + t * (v - y)});
        return Point{q.x(), q.y()};
      };
      auto b = at(0);
      for (int j = 1; j <= n; ++j) {
        auto e = at(double(j) / n);
        a.views[0][lineLayer].line(b, e);
        b = e;
      }
    }
  }
  template <class F> void valid(OGRPolygon &p, F f) {
    if (p.IsValid()) {
      f(p);
      return;
    }
    Geo fixed(p.MakeValid());
    ++a.repaired;
    require(bool(fixed), "无法修复多边形");
    bool found = false;
    parts(fixed.get(), [&](OGRGeometry *g) {
      if (auto v = dynamic_cast<OGRPolygon *>(g)) {
        found = true;
        f(*v);
      }
    });
    if (!found)
      ++a.skipped;
  }
  void piece(OGRPolygon &p, double shift) {
    for (auto r : p)
      for (int i = 0; i < r->getNumPoints(); ++i)
        r->setPoint(i, r->getX(i) - shift, r->getY(i));
    fill(p, a.views[1][target]);
    OGREnvelope env;
    p.getEnvelope(&env);
    if (env.MaxY < polarSouth - .25)
      return;
    Geo g(env.MinY < polarSouth - .25 ? p.Intersection(&north) : p.clone());
    require(bool(g), "北极裁剪失败");
    g->segmentize(.1);
    if (meridian != 0)
      parts(g.get(), [](OGRGeometry *o) {
        if (auto v = dynamic_cast<OGRPolygon *>(o))
          for (auto r : *v)
            for (int i = 0; i < r->getNumPoints(); ++i)
              r->setPoint(i, r->getX(i) + meridian, r->getY(i));
      });
    require(g->transform(proj.forward.get()) == OGRERR_NONE, "北极投影失败");
    parts(g.get(), [&](OGRGeometry *o) {
      if (auto v = dynamic_cast<OGRPolygon *>(o))
        valid(*v, [&](OGRPolygon &q) { fill(q, a.views[0][target]); });
    });
  }
  void polygon(OGRPolygon &p, bool outline) {
    // USNIC already splits the cap at the antimeridian. Keep holes on their
    // original side.
    if (target == Land)
      unwrap(p);
    if (p.getExteriorRing()->getNumPoints() < 4) {
      ++a.skipped;
      return;
    }
    valid(p, [&](OGRPolygon &poly) {
      retain(poly);
      // Take ice contours before tiling or clipping. Artificial tile edges
      // and the latitude cutoff must never become visible boundaries.
      if (outline || target != Land)
        for (auto r : poly)
          stroke(*r, target == Land   ? Coast
                     : target == Pack ? PackEdge
                                      : MarginalEdge);
      OGREnvelope env;
      poly.getEnvelope(&env);
      // Split the polar cap before projection so its two meridian edges
      // do not collapse onto each other in EPSG:3413.
      if (target != Land && env.MaxX - env.MinX > 180) {
        for (int left = -180; left < 180; left += 90) {
          auto tile = box(left, 0, left + 90);
          Geo slice(poly.Intersection(&tile));
          require(bool(slice), "冰区分片失败");
          parts(slice.get(), [&](OGRGeometry *o) {
            if (auto v = dynamic_cast<OGRPolygon *>(o))
              piece(*v, 0);
          });
        }
        return;
      }
      if (env.MinX >= meridian - 180 && env.MaxX <= meridian + 180) {
        piece(poly, meridian);
        return;
      }
      for (int k = int(floor((env.MinX - meridian + 180) / 360));
           k <= int(floor((env.MaxX - meridian + 180) / 360)); ++k) {
        double shift = meridian + 360 * k;
        auto strip = box(shift - 180, -90, shift + 180);
        Geo cut(poly.Intersection(&strip));
        require(bool(cut), "经度接缝分割失败");
        parts(cut.get(), [&](OGRGeometry *o) {
          if (auto v = dynamic_cast<OGRPolygon *>(o))
            piece(*v, shift);
        });
      }
    });
  }
  void read(QString path, QString overrideCrs, bool coast, bool outline = false,
            bool countries = false) {
    a.path = path;
    QFileInfo file(path);
    QString base = file.dir().filePath(file.completeBaseName());
    for (auto ext : {".shp", ".shx", ".dbf"})
      require(QFile::exists(base + ext), "缺少文件 " + base + ext);
    std::unique_ptr<GDALDataset> ds(static_cast<GDALDataset *>(
        GDALOpenEx(path.toUtf8(), GDAL_OF_VECTOR | GDAL_OF_VERBOSE_ERROR,
                   nullptr, nullptr, nullptr)));
    require(ds && ds->GetLayerCount(), "无法打开 SHP");
    auto l = ds->GetLayer(0);
    OGRSpatialReference src;
    if (!overrideCrs.isEmpty())
      require(src.SetFromUserInput(overrideCrs.toUtf8()) == OGRERR_NONE,
              "无效 CRS");
    else {
      require(QFile::exists(base + ".prj") && l->GetSpatialRef(),
              "缺少有效 .prj，请指定源 CRS");
      src = *l->GetSpatialRef();
    }
    auto t = conversion(src, epsg(4326));
    OGREnvelope e;
    require(l->GetExtent(&e) == OGRERR_NONE, "无法获取范围");
    auto type = wkbFlatten(l->GetGeomType());
    bool line = type == wkbLineString || type == wkbMultiLineString;
    require(line || type == wkbPolygon || type == wkbMultiPolygon,
            "图层类型不支持");
    require(!coast || line, "海岸线必须是线图层");
    if (line && !coast)
      a.warning = "仅显示海岸线，缺少全球陆地面";
    a.info +=
        QString("%1 %2 %3 %4 [%5,%6,%7,%8]\n")
            .arg(QString::fromUtf8(l->GetName()), OGRGeometryTypeToName(type),
                 QString::fromUtf8(src.GetName()))
            .arg(l->GetFeatureCount())
            .arg(e.MinX)
            .arg(e.MinY)
            .arg(e.MaxX)
            .arg(e.MaxY);
    OGRMultiPolygon all;
    CPLErrorReset();
    for (auto &&feature : *l) {
      auto g = feature->GetGeometryRef();
      if (!g || g->IsEmpty()) {
        ++a.empty;
        continue;
      }
      require(g->transform(t.get()) == OGRERR_NONE, "源 CRS 转换失败");
      parts(g, [&](OGRGeometry *part) {
        if (auto poly = dynamic_cast<OGRPolygon *>(part)) {
          if (countries)
            all.addGeometry(poly);
          else
            polygon(*poly, outline);
        } else if (auto r = dynamic_cast<OGRLineString *>(part))
          stroke(*r);
        else
          ++a.skipped;
      });
    }
    require(CPLGetLastErrorType() < CE_Failure, "读取失败");
    if (countries) {
      Geo merged(all.UnionCascaded());
      require(bool(merged), "行政区合并失败，请更换陆地面");
      parts(merged.get(), [&](OGRGeometry *g) {
        if (auto p = dynamic_cast<OGRPolygon *>(g))
          polygon(*p, true);
      });
    }
    if (!overrideCrs.isEmpty() && file.fileName().startsWith("ne_") &&
        file.fileName().endsWith("_land.shp")) {
      OGREnvelope bounds;
      for (auto point : a.views[1][Land].points)
        bounds.Merge(point[0], point[1]);
      require(bounds.MaxX - bounds.MinX > 350 &&
                  bounds.MaxY - bounds.MinY > 150,
              "转换后未覆盖全球，请检查源 CRS");
    }
    require(line ? !a.views[1][Coast].points.empty()
                 : !a.views[1][Land].indices.empty(),
            "没有可用几何");
  }
};
} // namespace
MapData loadMap(QString path, QString crs) {
  CPLErrorReset();
  path = QFileInfo(path).absoluteFilePath();
  auto a = std::make_shared<Atlas>();
  try {
    Builder b{*a};
    QFileInfo f(path);
    if (f.isDir()) {
      QDir d(path);
      path.clear();
      for (auto pattern :
           {"*land.shp", "*countries.shp", "*coastline.shp", "*coast.shp"}) {
        auto list = d.entryList({pattern}, QDir::Files);
        for (auto scale : {"10m", "50m", "110m", ""})
          for (auto name : list) {
            if (!path.isEmpty() || !name.contains(scale) ||
                name.contains("minor") || name.contains("ice") ||
                name.contains("island"))
              continue;
            auto candidate = d.filePath(name);
            std::unique_ptr<GDALDataset> ds(static_cast<GDALDataset *>(
                GDALOpenEx(candidate.toUtf8(), GDAL_OF_VECTOR, nullptr, nullptr,
                           nullptr)));
            if (!ds || !ds->GetLayerCount()) {
              if (list.size() == 1)
                path = candidate;
              continue;
            }
            auto l = ds->GetLayer(0);
            OGREnvelope env;
            auto type = wkbFlatten(l->GetGeomType());
            if (l->GetExtent(&env) != OGRERR_NONE ||
                env.MaxX - env.MinX < 350 || env.MaxY - env.MinY < 150)
              continue;
            bool expectLine = QString(pattern).contains("coast");
            if (expectLine
                    ? (type == wkbLineString || type == wkbMultiLineString)
                    : (type == wkbPolygon || type == wkbMultiPolygon))
              path = candidate;
          }
      }
      require(!path.isEmpty(),
              "目录 " + d.path() + " 未找到全球陆地面，请打开陆地图层");
    }
    auto name = QFileInfo(path).fileName().toLower();
    require(!name.contains("ice") && !name.contains("glaci") &&
                !name.contains("lake") && !name.contains("ocean"),
            "请选择全球陆地面");
    QString coast = path;
    coast.replace(QRegularExpression("_land\\.shp$",
                                     QRegularExpression::CaseInsensitiveOption),
                  "_coastline.shp");
    bool separate = coast != path && QFile::exists(coast) && crs.isEmpty();
    b.read(path, crs, false, !separate,
           name.contains("countries") || name.contains("admin_0"));
    if (separate && !a->warning.size())
      b.read(coast, {}, true);
    a->regions = b.regions;
    a->path = path;
    a->info +=
        QString("empty=%1 repaired=%2 skipped=%3 world=%4 polar=%5 triangles")
            .arg(a->empty)
            .arg(a->repaired)
            .arg(a->skipped)
            .arg(a->views[1][Land].indices.size() / 3)
            .arg(a->views[0][Land].indices.size() / 3);
  } catch (const QString &e) {
    a->error = (a->path.isEmpty() ? path : a->path) + "\n" + e;
  } catch (const std::exception &e) {
    a->error = path + "\n" + e.what();
  }
  return a;
}
void geometryTests() {
  Projection proj;
  const QRectF frame(425, 75, 750, 750);
  const QPointF half(proj.radius, proj.radius);
  for (double deg : {0., 29., 180., 342., 359.99}) {
    Camera cam;
    cam.rotate(deg);
    for (double lon : {-180., -179.999, 23., 179.999, 180.}) {
      auto p = proj.polar({lon, 71.});
      auto pixel = cam.screen(p, frame, half);
      auto ll = proj.geographic(cam.map(pixel, frame, half));
      require(std::abs(std::remainder(lon - ll.x(), 360.)) < 1.e-6 &&
                  std::abs(ll.y() - 71.) < 1.e-6,
              "rotated inverse / antimeridian");
      auto zoomed = cam;
      zoomed.magnify(9, p, half, false);
      require(QLineF(pixel, zoomed.screen(p, frame, half)).length() < 1.e-7,
              "rotated zoom anchor");
      auto drag = QPointF(64, -52);
      zoomed.center += zoomed.transform(-drag) / zoomed.scale(frame, half);
      require(QLineF(pixel + drag, zoomed.screen(p, frame, half)).length() <
                  1.e-7,
              "rotated drag");
    }
    cam.magnify(1000., {}, half, false);
    require(cam.zoom == 512., "zoom ceiling");
    cam.center = half * 2.;
    cam.limit(half, false);
    require(std::hypot(cam.center.x(), cam.center.y()) +
                    proj.radius / cam.zoom <=
                proj.radius + .00001,
            "polar extent");
    cam.rotate(-deg - 1.);
    require(std::abs(cam.rotation - 359.) < 1.e-8, "turn across zero");
  }
  require(std::abs(Camera::turnDelta({-1, .01}, {-1, -.01}) - 1.1458774) <
              1.e-6,
          "turn across +/-180");
  Camera global{{180, -90}, 4., 37.};
  global.limit({180, 90}, true);
  require(global.rotation == 0. && global.center == QPointF(135, -67.5),
          "world bounds");
  double cases[][4] = {{0, 90, 0, 0},
                       {-45, 60, 0, -3323160.2706},
                       {45, 60, 3323160.2706, 0},
                       {135, 60, 0, 3323160.2706},
                       {120, 74, 451415.0506, 1684703.904},
                       {179.5, 70, -1533538.759, 1560540.3786},
                       {-179.5, 70, -1560540.3786, 1533538.759}};
  for (auto &v : cases) {
    auto p = proj.polar({v[0], v[1]});
    require(std::hypot(p.x() - v[2], p.y() - v[3]) < 1, "EPSG:3413");
    auto ll = proj.geographic(p);
    require(abs(ll.y() - v[1]) < 1e-5 &&
                (v[1] == 90 || abs(std::remainder(ll.x() - v[0], 360.)) < 1e-5),
            "inverse");
  }
  for (bool world : {false, true})
    for (auto s : {QSize(600, 1300), QSize(1800, 700)}) {
      Camera c;
      QPointF half =
          world ? QPointF(180, 90) : QPointF(proj.radius, proj.radius);
      auto pos = QPointF(s.width() * .55, s.height() * .54);
      auto anchor = c.map(pos, s, half);
      c.magnify(4, anchor, half, world);
      require((c.screen(anchor, s, half) - pos).manhattanLength() < 1, "zoom");
    }
  Atlas a;
  Builder b{a};
  OGRGeometry *raw = nullptr;
  require(OGRGeometryFactory::createFromWkt(
              "MULTIPOLYGON (((179 59,-179 59,-179 63,179 63,179 59)),((0 70,4 "
              "70,4 74,0 74,0 70),(1 71,1 73,3 73,3 71,1 71)))",
              nullptr, &raw) == OGRERR_NONE,
          "fixture");
  Geo g(raw);
  parts(g.get(), [&](OGRGeometry *o) { b.polygon(*o->toPolygon(), true); });
  auto &m = a.views[1][Land];
  double area = 0;
  for (size_t i = 0; i < m.indices.size(); i += 3) {
    auto x = m.points[m.indices[i]], y = m.points[m.indices[i + 1]],
         z = m.points[m.indices[i + 2]];
    area +=
        abs((y[0] - x[0]) * (z[1] - x[1]) - (z[0] - x[0]) * (y[1] - x[1])) / 2;
  }
  require(abs(area - 20) < 1e-7, "hole or seam");
  auto &lines = a.views[1][Coast].points;
  for (size_t i = 0; i < lines.size(); i += 2)
    require(abs(lines[i][0] - lines[i + 1][0]) <= 4 &&
                !(abs(lines[i][0]) == 180 && lines[i][0] == lines[i + 1][0]),
            "coast seam");
  bool belowOldRim = false, clipped = false;
  auto extra = box(15, polarSouth - 1, 17);
  b.polygon(extra, true);
  for (auto p : a.views[0][Land].points) {
    auto ll = proj.geographic({p[0], p[1]});
    require(ll.y() > polarSouth - .251, "clip");
    belowOldRim |= ll.y() < rim && ll.y() > polarSouth;
    if (abs(ll.y() - polarSouth + .25) < .001)
      clipped = true;
  }
  require(clipped && belowOldRim, "missing expanded polar geometry");
  QTemporaryDir tmp;
  require(tmp.isValid(), "temporary directory");
  auto path = tmp.filePath("测试 land.shp");
  auto driver = GetGDALDriverManager()->GetDriverByName("ESRI Shapefile");
  require(driver != nullptr, "missing SHP driver");
  {
    std::unique_ptr<GDALDataset> ds(
        driver->Create(path.toUtf8(), 0, 0, 0, GDT_Unknown, nullptr));
    require(bool(ds), "create test fixture");
    auto layer = ds->CreateLayer("land", nullptr, wkbPolygon, nullptr);
    require(layer != nullptr, "create layer");
    OGRFeature feature(layer->GetLayerDefn());
    feature.SetGeometry(g.get());
    require(layer->CreateFeature(&feature) == OGRERR_NONE, "write layer");
  }
  require(loadMap(path)->error.contains(".prj"), "missing CRS");
  require(!loadMap(path, "EPSG:9999999")->error.isEmpty(), "invalid CRS");
  auto manual = loadMap(path, "EPSG:4326");
  require(manual->error.isEmpty(), manual->error);
  require(QFile::remove(tmp.filePath("测试 land.shx")) &&
              loadMap(path)->error.contains(".shx"),
          "missing index");
}

QDate iceProductDate(QString stem) {
  static const QRegularExpression name(
      "^nic_miz([0-9]{4})([0-9]{3})nc_pl_a$",
      QRegularExpression::CaseInsensitiveOption);
  auto m = name.match(stem);
  QDate first(m.captured(1).toInt(), 1, 1);
  int day = m.captured(2).toInt();
  return first.isValid() && day >= 1 && day <= first.daysInYear()
             ? first.addDays(day - 1)
             : QDate();
}
MapData readIce(const QString &archive) {
  auto a = std::make_shared<Atlas>();
  try {
    CPLErrorReset();
    QString root = "/vsizip/{" + QFileInfo(archive).absoluteFilePath() + "}/";
    char **files = VSIReadDir(root.toUtf8());
    QStringList entries;
    for (int i = 0; files && files[i]; ++i)
      entries << QString::fromUtf8(files[i]);
    CSLDestroy(files);
    QString stem;
    for (auto name : entries)
      if (name.endsWith(".shp") && iceProductDate(name.chopped(4)).isValid())
        stem = name.chopped(4);
    a->iceDate = iceProductDate(stem);
    require(a->iceDate.isValid() && a->iceDate <= QDate::currentDate(),
            "无法识别 USNIC 日冰图日期");
    for (auto ext : {".shp", ".dbf", ".shx", ".prj"}) {
      VSIStatBufL st;
      require(VSIStatL((root + stem + ext).toUtf8(), &st) == 0 &&
                  st.st_size > 0 && st.st_size < 128 * 1024 * 1024,
              "冰区文件缺失或大小异常");
    }
    const char *allowed[] = {"ESRI Shapefile", nullptr};
    std::unique_ptr<GDALDataset> ds(static_cast<GDALDataset *>(GDALOpenEx(
        (root + stem + ".shp").toUtf8(), GDAL_OF_VECTOR | GDAL_OF_VERBOSE_ERROR,
        allowed, nullptr, nullptr)));
    require(ds && ds->GetLayerCount() == 1, "无法读取冰区 SHP");
    auto l = ds->GetLayer(0);
    int code = l->GetLayerDefn()->GetFieldIndex("ICECODE");
    require(code >= 0 && l->GetSpatialRef(), "缺少 ICECODE 或坐标系");
    auto t = conversion(*l->GetSpatialRef(), epsg(4326));
    Builder builder{*a};
    int marginal = 0, pack = 0;
    for (auto &&f : *l) {
      builder.sourceId = int(f->GetFID());
      auto g = f->GetGeometryRef();
      require(g && !g->IsEmpty() && g->transform(t.get()) == OGRERR_NONE,
              "冰区几何无效");
      OGREnvelope e;
      g->getEnvelope(&e);
      require(e.MinY >= 0 && e.MaxY <= 90.000001 && e.MinX >= -180.000001 &&
                  e.MaxX <= 180.000001,
              "冰区范围异常");
      auto value = QString::fromUtf8(f->GetFieldAsString(code)).trimmed();
      if (value == "CT18") {
        builder.target = Marginal;
        ++marginal;
      } else if (value == "CT81") {
        builder.target = Pack;
        ++pack;
      } else
        throw QString("未知 ICECODE ") + value;
      parts(g, [&](OGRGeometry *o) {
        auto p = dynamic_cast<OGRPolygon *>(o);
        require(p != nullptr, "冰区类型应为面");
        builder.polygon(*p, false);
      });
    }
    require(pack + marginal == l->GetFeatureCount() &&
                CPLGetLastErrorType() < CE_Failure && !a->skipped,
            "冰区数据不完整");
    for (auto &view : a->views)
      require(!view[Pack].indices.empty() || !view[Marginal].indices.empty(),
              "冰区网格为空");
    a->regions = builder.regions;
    a->marginalCount = marginal;
    a->packCount = pack;
    QFile zip(archive);
    QCryptographicHash digest(QCryptographicHash::Sha256);
    require(zip.open(QIODevice::ReadOnly) && digest.addData(&zip),
            "无法计算冰图摘要");
    a->sha256 = QString::fromLatin1(digest.result().toHex());
    a->path = archive;
    a->info = QString("%1  CT18=%2 CT81=%3  修复=%4")
                  .arg(stem)
                  .arg(marginal)
                  .arg(pack)
                  .arg(a->repaired);
  } catch (const QString &e) {
    a->error = e;
  } catch (const std::exception &e) {
    a->error = e.what();
  }
  return a;
}
