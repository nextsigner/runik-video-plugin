#include "mpv.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QStandardPaths>

#include <clocale>
#include <dlfcn.h>
#ifdef Q_OS_ANDROID
#include <jni.h>
#include <QJniEnvironment>
#endif

static Mpv::Funciones s_f;
static bool s_cargado = false;

const Mpv::Funciones &Mpv::f() { return s_f; }

static QString privada()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/plugins/runik-video-mpv");
}

static bool copiar(const QString &origen, const QString &destino)
{
    if (QFile::exists(destino) && QFileInfo(destino).size() == QFileInfo(origen).size())
        return true;
    // Primero con otro nombre: si se corta, o hay otra ventana de Runik, no queda una copia a medias
    const QString temporal = destino + QStringLiteral(".%1.tmp").arg(QCoreApplication::applicationPid());
    QFile::remove(temporal);
    bool ok = QFile::copy(origen, temporal) && QFileInfo(temporal).size() == QFileInfo(origen).size()
              && QFile::setPermissions(temporal, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    if (ok) {
        QFile::remove(destino);
        ok = QFile::rename(temporal, destino) || QFile::exists(destino);
    }
    QFile::remove(temporal);
    return ok;
}

QString Mpv::cargar(const QString &carpeta)
{
    if (s_cargado)
        return QString();
#if !defined(Q_OS_ANDROID)
    const QString abi = QStringLiteral("linux-") + QSysInfo::buildCpuArchitecture();   // igual que Runik
#elif defined(__aarch64__)
    const QString abi = QStringLiteral("arm64-v8a");
#else
    const QString abi = QStringLiteral("armeabi-v7a");
#endif
    const QDir origen(carpeta + QStringLiteral("/mpv/") + abi);
    QStringList faltan = origen.entryList({QStringLiteral("*.so")}, QDir::Files, QDir::Name);
    QFile version(carpeta + QStringLiteral("/mpv/VERSION.txt"));
    if (!faltan.contains(QStringLiteral("libmpv.so")) || !version.open(QIODevice::ReadOnly))
        return QStringLiteral("Faltan las librerías de mpv en el plugin. Hay que actualizarlo");

    // Android no deja cargar librerías desde Documents: se copian a la carpeta privada de Runik
    const QString marca = QString::fromLatin1(
        QCryptographicHash::hash(version.readAll(), QCryptographicHash::Sha256).toHex().left(16));
    QDir base(privada());
    const QDir destino(base.filePath(marca));
    if (!base.mkpath(marca))
        return QStringLiteral("No se pudo crear la carpeta de mpv");
    for (const QString &n : std::as_const(faltan)) {
        if (!copiar(origen.filePath(n), destino.filePath(n)))
            return QStringLiteral("No se pudo copiar ") + n + QStringLiteral(". Puede faltar espacio");
    }
    const QStringList viejas = base.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &v : viejas) {
        if (v != marca)
            QDir(base.filePath(v)).removeRecursively();
    }

    // Se abren en el orden que pidan sus dependencias: las que todavía no pueden, en la vuelta siguiente
    void *mpv = nullptr, *codec = nullptr;
    QString error;
    while (!faltan.isEmpty()) {
        QStringList quedan;
        for (const QString &n : std::as_const(faltan)) {
            void *l = dlopen(destino.filePath(n).toUtf8().constData(), RTLD_NOW | RTLD_LOCAL);
            if (!l) {
                error = QString::fromUtf8(dlerror());
                quedan.append(n);
            } else if (n == QLatin1String("libmpv.so")) {
                mpv = l;
            } else if (n == QLatin1String("libmvcodec.so")) {
                codec = l;
            }
        }
        if (quedan.size() == faltan.size())
            return QStringLiteral("No se pudo cargar mpv: ") + error;
        faltan = quedan;
    }

#define X(nombre) \
    s_f.nombre = reinterpret_cast<decltype(&::nombre)>(dlsym(mpv, #nombre)); \
    if (!s_f.nombre) \
        return QStringLiteral("La librería de mpv no tiene " #nombre);
    MPV_FUNCIONES(X)
#undef X

#ifdef Q_OS_ANDROID
    // FFmpeg usa los decodificadores del teléfono, y mpv el sonido, a través de Java
    using PonerJava = int (*)(void *, void *);
    if (auto poner = codec ? reinterpret_cast<PonerJava>(dlsym(codec, "av_jni_set_java_vm")) : nullptr)
        poner(QJniEnvironment::javaVM(), nullptr);
#else
    Q_UNUSED(codec)
#endif

    setlocale(LC_NUMERIC, "C");   // lo pide mpv
    s_cargado = true;
    qInfo() << "runik-video-plugin: mpv cargado";
    return QString();
}

QString Mpv::carpetaLetras()
{
#ifndef Q_OS_ANDROID
    return QStringLiteral("/usr/share/fonts/dejavu");
#else
    const QString carpeta = privada() + QStringLiteral("-letras");
    QDir().mkpath(carpeta);
    // Solo estas: en /system/fonts hay cientos de MB y mpv las leería todas
    static const char *const letras[] = {"Roboto-Regular.ttf", "Roboto-Bold.ttf", "NotoSansSymbols-Regular-Subsetted.ttf"};
    for (const char *l : letras) {
        const QString origen = QStringLiteral("/system/fonts/") + QLatin1String(l);
        if (QFile::exists(origen))
            copiar(origen, carpeta + QLatin1Char('/') + QLatin1String(l));
    }
    return carpeta;
#endif
}

QString Mpv::certificados()
{
    static QString archivo;
    if (!archivo.isEmpty())
        return archivo;
    QByteArray todos;
    const QList<QSslCertificate> lista = QSslConfiguration::systemCaCertificates();
    for (const QSslCertificate &c : lista)
        todos += c.toPem();
    if (todos.isEmpty())
        return QString();
    QFile f(privada() + QStringLiteral("-certificados.pem"));
    if (!f.open(QIODevice::WriteOnly) || f.write(todos) != todos.size())
        return QString();
    return archivo = f.fileName();
}
