#include "WebServer.h"
#include "MathParser.h"
#include <QPointF>
#include <QTcpServer>
#include <QTcpSocket>
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QRandomGenerator>
#include <QDebug>
#include <cmath>
#include <QUrl>
#include <QCryptographicHash>
#include <QTextStream>

WebServer::WebServer(QObject *parent)
    : QObject(parent), server(new QTcpServer(this))
{
    connect(server, &QTcpServer::newConnection, this, &WebServer::handleNewConnection);
    initErrorLogger();
}

WebServer::~WebServer()
{
    stopServer();
}

void WebServer::initErrorLogger()
{
    QFile logFile("server_error_log.txt");
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream stream(&logFile);
        stream << "\n=== Server started: " << QDateTime::currentDateTime().toString() << " ===\n";
        logFile.close();
    }
}

void WebServer::logError(const QString &errorType, const QString &errorMessage, const QString &context)
{
    QString logEntry = QString("[%1] [%2] %3 | Context: %4\n")
    .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"))
        .arg(errorType)
        .arg(errorMessage)
        .arg(context);

    QFile logFile("server_error_log.txt");
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream stream(&logFile);
        stream << logEntry;
        logFile.close();
    }
    qDebug() << "SERVER ERROR:" << errorType << ":" << errorMessage << "| Context:" << context;
}

QString WebServer::errorString() const
{
    return server->errorString();
}

void WebServer::setDatabase(const QSqlDatabase &database)
{
    this->db = database;
}

bool WebServer::startServer(quint16 port)
{
    logError("INFO", QString("Запуск сервера на порту %1").arg(port), "startServer");

    if (!db.isOpen()) {
        logError("CRITICAL", "База данных не подключена!", "startServer::dbCheck");
        qCritical() << "База данных не подключена!";
        return false;
    }

    if (!server->listen(QHostAddress::AnyIPv4, port)) {
        if (!server->listen(QHostAddress::AnyIPv6, port)) {
            if (!server->listen(QHostAddress::Any, port)) {
                logError("NETWORK", QString("Не удалось запустить сервер на порту %1: %2")
                                        .arg(port).arg(server->errorString()),
                         "startServer::listen");
                qCritical() << "Не удалось запустить сервер на порту" << port << ":" << server->errorString();
                return false;
            }
        }
    }

    logError("INFO", QString("Сервер запущен на порту %1").arg(port), "startServer::success");
    qDebug() << "Сервер запущен на порту" << port;
    return true;
}

void WebServer::stopServer()
{
    logError("INFO", "Остановка сервера", "stopServer");
    QList<QTcpSocket*> sockets = clientSessions.keys();

    for (auto socket : sockets) {
        socket->close();
        socket->deleteLater();
    }

    clientSessions.clear();

    server->close();

    logError("INFO", "Сервер остановлен", "stopServer::stopped");
    qDebug() << "Сервер остановлен";
}

void WebServer::handleNewConnection()
{
    while (server->hasPendingConnections()) {
        QTcpSocket *client = server->nextPendingConnection();
        connect(client, &QTcpSocket::readyRead, this, &WebServer::readClientData);
        connect(client, &QTcpSocket::disconnected, this, &WebServer::clientDisconnected);

        QString clientInfo = QString("%1:%2").arg(client->peerAddress().toString()).arg(client->peerPort());
        logError("INFO", QString("Новое подключение: %1").arg(clientInfo), "handleNewConnection");
        qDebug() << "Новое подключение:" << client->peerAddress().toString();
    }
}

void WebServer::clientDisconnected()
{
    QTcpSocket *client = qobject_cast<QTcpSocket*>(sender());
    if (client) {
        QString clientInfo = QString("%1:%2").arg(client->peerAddress().toString()).arg(client->peerPort());
        clientSessions.remove(client);
        client->deleteLater();

        logError("INFO", QString("Клиент отключён: %1").arg(clientInfo), "clientDisconnected");
        qDebug() << "Клиент отключён";
    }
}

void WebServer::readClientData()
{
    QTcpSocket *client = qobject_cast<QTcpSocket*>(sender());
    if (!client) return;

    QByteArray &buffer = requestBuffers[client];
    buffer.append(client->readAll());

    if (!buffer.contains("\r\n\r\n")) {
        return;
    }

    int headerEnd = buffer.indexOf("\r\n\r\n");
    QByteArray header = buffer.left(headerEnd);
    QStringList lines = QString::fromUtf8(header).split("\r\n");

    if (lines.isEmpty()) return;

    int contentLength = -1;
    for (const QString &line : lines) {
        if (line.startsWith("Content-Length:", Qt::CaseInsensitive)) {
            contentLength = line.mid(15).trimmed().toInt();
            break;
        }
    }

    int expectedTotal = headerEnd + 4 + contentLength;
    if (buffer.size() < expectedTotal) {
        return;
    }

    QString request = QString::fromUtf8(buffer);
    logError("REQUEST", QString("Полный запрос получен от %1:%2, размер: %3 байт")
                            .arg(client->peerAddress().toString())
                            .arg(client->peerPort())
                            .arg(buffer.size()),
             "readClientData::full");

    QString response = handleRequest(request, client);
    client->write(response.toUtf8());
    client->disconnectFromHost();

    requestBuffers.remove(client);
}

QString WebServer::handleRequest(const QString &rawRequest, QTcpSocket *client)
{
    if (rawRequest.isEmpty()) {
        logError("HTTP", "Пустой запрос", "handleRequest");
        return "HTTP/1.1 400 Bad Request\r\n\r\n";
    }

    QStringList lines = rawRequest.split("\r\n");
    if (lines.isEmpty()) {
        logError("HTTP", "Некорректный запрос (нет строк)", "handleRequest");
        return "HTTP/1.1 400 Bad Request\r\n\r\n";
    }

    QString firstLine = lines[0];
    QStringList parts = firstLine.split(" ");
    if (parts.size() < 2) {
        logError("HTTP", "Некорректный запрос (мало частей)", "handleRequest");
        return "HTTP/1.1 400 Bad Request\r\n\r\n";
    }

    QString method = parts[0];
    QString path = parts[1];

    logError("HTTP", QString("Запрос: %1 %2").arg(method).arg(path), "handleRequest");
    qDebug() << "HTTP" << method << path;

    QString body;
    bool inBody = false;
    for (int i = 1; i < lines.size(); i++) {
        if (lines[i].isEmpty()) {
            inBody = true;
            continue;
        }
        if (inBody) {
            body += lines[i];
        }
    }

    if (path.startsWith("/api/")) {
        QString apiPath = path.mid(5); // Убираем "/api/"
        return handleApiRequest(method, apiPath, body, client);
    }

    if (path == "/" || path == "/index.html" || path.isEmpty()) {
        return serveStaticFile(":/index.html", "text/html");
    }
    else if (path == "/styles.css") {
        return serveStaticFile(":/styles.css", "text/css");
    }
    else if (path == "/script.js") {
        return serveStaticFile(":/script.js", "application/javascript");
    }

    logError("HTTP", QString("Путь не найден: %1").arg(path), "handleRequest::notFound");
    return "HTTP/1.1 404 Not Found\r\n\r\n";
}

QString WebServer::serveStaticFile(const QString &resourcePath, const QString &contentType)
{
    QFile file(resourcePath);
    if (file.exists() && file.open(QIODevice::ReadOnly)) {
        QByteArray content = file.readAll();
        file.close();

        return QString("HTTP/1.1 200 OK\r\n"
                       "Content-Type: %1; charset=utf-8\r\n"
                       "Content-Length: %2\r\n"
                       "Connection: close\r\n"
                       "\r\n")
                   .arg(contentType)
                   .arg(content.size()) +
               QString::fromUtf8(content);
    } else {
        logError("FILE", QString("Ресурс не найден: %1").arg(resourcePath), "serveStaticFile");
        return "HTTP/1.1 404 Not Found\r\n\r\n";
    }
}

QString WebServer::handleApiRequest(const QString &method, const QString &path,
                                    const QString &body, QTcpSocket *client)
{
    logError("API", QString("API Request: %1 %2, Body size: %3")
                 .arg(method).arg(path).arg(body.size()),
                 "handleApiRequest");

    QJsonDocument jsonDoc;
    QString sessionId;

    if (!body.isEmpty()) {
        QJsonParseError parseError;
        jsonDoc = QJsonDocument::fromJson(body.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError && !path.contains("calculate")) {
            logError("JSON", QString("Ошибка парсинга JSON: %1").arg(parseError.errorString()),
                     "handleApiRequest::parseJSON");
            return generateJsonResponse({{"success", false}, {"error", "Invalid JSON"}});
        }

        if (!jsonDoc.isNull()) {
            QJsonObject jsonObj = jsonDoc.object();
            if (jsonObj.contains("sessionId")) {
                sessionId = jsonObj["sessionId"].toString();
            }
        }
    }

    logError("SESSION", QString("SessionId: %1").arg(sessionId), "handleApiRequest");

    if (path == "register" && method == "POST") {
        return handleRegister(jsonDoc.object());
    }
    else if (path == "login" && method == "POST") {
        return handleLogin(jsonDoc.object(), client);
    }
    else if (path == "logout" && method == "GET") {
        return handleLogout(client);
    }
    else if (path == "plot" && method == "POST") {
        return handlePlotGraph(jsonDoc.object(), sessionId);
    }
    else if (path == "history" && (method == "POST" || method == "GET")) {
        return handleGetHistory(sessionId.isEmpty() ? QString() : sessionId);
    }
    else if (path == "calculate" && method == "POST") {
        return handleCalculate(jsonDoc.object());
    }
    else if (path == "delete" && method == "POST") {
        return handleDeleteGraph(jsonDoc.object(), sessionId);
    }
    else if (path == "clearHistory" && method == "POST") {
        return handleClearHistory(sessionId);
    } else if (path == "derivative" && method == "POST") {
        return handleDerivative(jsonDoc.object());
    } else {
        logError("API", QString("API endpoint не найден: %1 %2").arg(method).arg(path),
                 "handleApiRequest::notFound");
        return generateJsonResponse({{"success", false}, {"error", "API endpoint not found"}});
    }
}

QString WebServer::handleRegister(const QJsonObject &data)
{
    QString username = data["username"].toString();
    QString password = data["password"].toString();

    logError("REGISTER", QString("Регистрация пользователя: %1").arg(username), "handleRegister");

    if (username.isEmpty() || password.isEmpty()) {
        logError("VALIDATION", "Пустое имя пользователя или пароль", "handleRegister::validation");
        return generateJsonResponse({{"success", false}, {"error", "Username and password required"}});
    }

    if (username.length() < 3) {
        logError("VALIDATION", "Имя пользователя слишком короткое", "handleRegister::validation");
        return generateJsonResponse({{"success", false}, {"error", "Имя пользователя должно состоять из 3 и болеее символов"}});
    }

    if (password.length() < 6) {
        logError("VALIDATION", "Пароль слишком короткий", "handleRegister::validation");
        return generateJsonResponse({{"success", false}, {"error", "Пароль должен состоять из 6 и более символов"}});
    }

    db.transaction();

    try {
        QSqlQuery checkQuery;
        checkQuery.prepare("SELECT id FROM users WHERE username = :username");
        checkQuery.bindValue(":username", username);

        if (!checkQuery.exec()) {
            logError("DATABASE", QString("Ошибка проверки пользователя: %1")
                                     .arg(checkQuery.lastError().text()),
                     "handleRegister::checkQuery");
            db.rollback();
            return generateJsonResponse({{"success", false}, {"error", "Database error: " + checkQuery.lastError().text()}});
        }

        if (checkQuery.next()) {
            logError("WARNING", QString("Пользователь уже существует: %1").arg(username), "handleRegister::userExists");
            db.rollback();
            return generateJsonResponse({{"success", false}, {"error", "Пользователь уже существует"}});
        }

        QByteArray hash = QCryptographicHash::hash(password.toUtf8(), QCryptographicHash::Sha256);
        QString hashStr = QString(hash.toHex());

        QSqlQuery insertQuery;
        insertQuery.prepare("INSERT INTO users (username, password) VALUES (:username, :password)");
        insertQuery.bindValue(":username", username);
        insertQuery.bindValue(":password", hashStr);

        if (!insertQuery.exec()) {
            logError("DATABASE", QString("Ошибка регистрации: %1")
                                     .arg(insertQuery.lastError().text()),
                     "handleRegister::insertQuery");
            db.rollback();
            return generateJsonResponse({{"success", false}, {"error", "Registration failed: " + insertQuery.lastError().text()}});
        }

        db.commit();

        logError("INFO", QString("Пользователь успешно зарегистрирован: %1").arg(username),
                 "handleRegister::success");
        return generateJsonResponse({
            {"success", true},
            {"message", "User registered successfully"}
        });
    } catch (...) {
        logError("EXCEPTION", "Ошибка транзакции при регистрации", "handleRegister::transaction");
        db.rollback();
        return generateJsonResponse({{"success", false}, {"error", "Registration failed due to transaction error"}});
    }
}

QString WebServer::handleLogin(const QJsonObject &data, QTcpSocket *client)
{
    QString username = data["username"].toString();
    QString password = data["password"].toString();

    logError("LOGIN", QString("Вход пользователя: %1").arg(username), "handleLogin");

    if (username.isEmpty() || password.isEmpty()) {
        logError("VALIDATION", "Пустое имя пользователя или пароль", "handleLogin::validation");
        return generateJsonResponse({{"success", false}, {"error", "Username and password required"}});
    }

    QSqlQuery query;
    query.prepare("SELECT id, password FROM users WHERE username = :username");
    query.bindValue(":username", username);

    if (!query.exec()) {
        logError("DATABASE", QString("Ошибка запроса к БД: %1").arg(query.lastError().text()),
                 "handleLogin::selectQuery");
        return generateJsonResponse({{"success", false}, {"error", "Database error: " + query.lastError().text()}});
    }

    if (!query.next()) {
        logError("WARNING", QString("Пользователь не найден: %1").arg(username), "handleLogin::userNotFound");
        return generateJsonResponse({{"success", false}, {"error", "Пользователь не найден"}});
    }

    int userId = query.value(0).toInt();
    QString storedHash = query.value(1).toString();

    QByteArray hash = QCryptographicHash::hash(password.toUtf8(), QCryptographicHash::Sha256);
    QString hashStr = QString(hash.toHex());

    if (storedHash != hashStr) {
        logError("AUTH", QString("Неверный пароль для пользователя: %1").arg(username), "handleLogin::invalidPassword");
        return generateJsonResponse({{"success", false}, {"error", "Неправильный пароль"}});
    }

    QString sessionId = createSession(username);
    clientSessions[client] = sessionId;

    logError("INFO", QString("Успешный вход: %1, session: %2").arg(username).arg(sessionId),
             "handleLogin::success");
    qDebug() << "User" << username << "logged in, session:" << sessionId;

    return generateJsonResponse({
        {"success", true},
        {"message", "Login successful"},
        {"username", username},
        {"sessionId", sessionId}
    });
}

QString WebServer::createSession(const QString &username)
{
    logError("INFO", QString("Создание сессии для пользователя: %1").arg(username), "createSession");

    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMddhhmmsszzz");
    QString random = QString::number(QRandomGenerator::global()->generate64(), 16);
    return username + "_" + timestamp + "_" + random;
}

bool WebServer::validateSession(const QString &sessionId, QString &username)
{
    if (sessionId.contains("_")) {
        QStringList parts = sessionId.split("_");
        if (parts.size() >= 3) {
            username = parts[0];

            logError("SESSION", QString("Сессия валидна: %1 -> %2").arg(sessionId).arg(username),
                     "validateSession");
            return true;
        }
    }

    logError("SESSION", QString("Невалидная сессия: %1").arg(sessionId), "validateSession::invalid");
    return false;
}

QString WebServer::handlePlotGraph(const QJsonObject &data, const QString &sessionId)
{
    QString function = data["function"].toString();
    QJsonArray pointsArray = data["points"].toArray();
    double fromX = data["fromX"].toDouble();
    double toX = data["toX"].toDouble();

    logError("PLOT", QString("Сохранение графика: %1, точек: %2").arg(function).arg(pointsArray.size()),
             "handlePlotGraph");

    if (sessionId.isEmpty()) {
        logError("AUTH", "Отсутствует sessionId", "handlePlotGraph::noSession");
        return generateJsonResponse({{"success", false}, {"error", "Session ID required"}});
    }

    QString username;
    if (!validateSession(sessionId, username)) {
        logError("AUTH", QString("Невалидная сессия: %1").arg(sessionId), "handlePlotGraph::invalidSession");
        return generateJsonResponse({{"success", false}, {"error", "Invalid session"}});
    }

    QSqlQuery userQuery;
    userQuery.prepare("SELECT id FROM users WHERE username = :username");
    userQuery.bindValue(":username", username);

    if (!userQuery.exec()) {
        logError("DATABASE", QString("Ошибка поиска пользователя: %1")
                                 .arg(userQuery.lastError().text()),
                 "handlePlotGraph::userQuery");
        return generateJsonResponse({{"success", false}, {"error", "Database error: " + userQuery.lastError().text()}});
    }

    if (!userQuery.next()) {
        logError("WARNING", QString("Пользователь не найден: %1").arg(username), "handlePlotGraph::userNotFound");
        return generateJsonResponse({{"success", false}, {"error", "User not found"}});
    }

    int userId = userQuery.value(0).toInt();

    QString pointsStr;
    for (const QJsonValue &pointVal : pointsArray) {
        QJsonObject point = pointVal.toObject();
        double x = point["x"].toDouble();
        double y = point["y"].toDouble();
        pointsStr += QString::number(x, 'f', 10) + "," + QString::number(y, 'f', 10) + ";";
    }

    db.transaction();

    try {
        QSqlQuery insertQuery;
        insertQuery.prepare(
            "INSERT INTO graphs (user_id, function, points, from_x, to_x) "
            "VALUES (:user_id, :function, :points, :from_x, :to_x)"
            );
        insertQuery.bindValue(":user_id", userId);
        insertQuery.bindValue(":function", function);
        insertQuery.bindValue(":points", pointsStr);
        insertQuery.bindValue(":from_x", fromX);
        insertQuery.bindValue(":to_x", toX);

        if (!insertQuery.exec()) {
            logError("DATABASE", QString("Ошибка сохранения графика: %1")
                                     .arg(insertQuery.lastError().text()),
                     "handlePlotGraph::insertQuery");
            db.rollback();
            return generateJsonResponse({{"success", false}, {"error", "Failed to save graph: " + insertQuery.lastError().text()}});
        }

        db.commit();

        logError("INFO", QString("График сохранен: пользователь=%1, функция=%2, точек=%3")
                             .arg(username).arg(function).arg(pointsArray.size()),
                 "handlePlotGraph::success");
        return generateJsonResponse({
            {"success", true},
            {"message", "Graph saved successfully"},
            {"pointsCount", pointsArray.size()}
        });
    } catch (...) {
        logError("EXCEPTION", "Ошибка транзакции при сохранении графика", "handlePlotGraph::transaction");
        db.rollback();
        return generateJsonResponse({{"success", false}, {"error", "Failed to save graph due to transaction error"}});
    }
}

QString WebServer::handleGetHistory(const QString &sessionId)
{
    logError("HISTORY", QString("Получение истории для сессии: %1").arg(sessionId), "handleGetHistory");

    if (sessionId.isEmpty()) {
        logError("AUTH", "Сессия не указана", "handleGetHistory::noSession");
        return generateJsonResponse({{"success", false}, {"error", "Not logged in"}});
    }

    QString username;
    if (!validateSession(sessionId, username)) {
        logError("AUTH", QString("Невалидная сессия: %1").arg(sessionId), "handleGetHistory::invalidSession");
        return generateJsonResponse({{"success", false}, {"error", "Invalid session"}});
    }

    QSqlQuery userQuery;
    userQuery.prepare("SELECT id FROM users WHERE username = :username");
    userQuery.bindValue(":username", username);

    if (!userQuery.exec()) {
        logError("DATABASE", QString("Ошибка поиска пользователя: %1")
                                 .arg(userQuery.lastError().text()),
                 "handleGetHistory::userQuery");
        return generateJsonResponse({{"success", false}, {"error", "Database error: " + userQuery.lastError().text()}});
    }

    if (!userQuery.next()) {
        logError("WARNING", QString("Пользователь не найден: %1").arg(username), "handleGetHistory::userNotFound");
        return generateJsonResponse({{"success", false}, {"error", "User not found"}});
    }

    int userId = userQuery.value(0).toInt();

    QSqlQuery historyQuery;
    historyQuery.prepare(
        "SELECT id, function, points, from_x, to_x, "
        "to_char(created_at, 'YYYY-MM-DD HH24:MI:SS') as created_at "
        "FROM graphs WHERE user_id = :user_id ORDER BY created_at DESC LIMIT 20"
        );
    historyQuery.bindValue(":user_id", userId);

    if (!historyQuery.exec()) {
        logError("DATABASE", QString("Ошибка получения истории: %1")
                                 .arg(historyQuery.lastError().text()),
                 "handleGetHistory::historyQuery");
        return generateJsonResponse({{"success", false}, {"error", "Database error: " + historyQuery.lastError().text()}});
    }

    QJsonArray historyArray;
    int count = 0;
    while (historyQuery.next()) {
        int graphId = historyQuery.value(0).toInt();
        QString function = historyQuery.value(1).toString();
        QString points = historyQuery.value(2).toString();
        double fromX = historyQuery.value(3).toDouble();
        double toX = historyQuery.value(4).toDouble();
        QString date = historyQuery.value(5).toString();

        QJsonObject historyItem;
        historyItem["id"] = graphId;
        historyItem["function"] = function;
        historyItem["points"] = points;
        historyItem["fromX"] = fromX;
        historyItem["toX"] = toX;
        historyItem["date"] = date;
        historyItem["pointsCount"] = points.split(";", Qt::SkipEmptyParts).size();

        historyArray.append(historyItem);
        count++;
    }

    logError("INFO", QString("Загружено %1 графиков из истории для пользователя %2")
                         .arg(count).arg(username),
             "handleGetHistory::success");

    return generateJsonResponse({
        {"success", true},
        {"history", historyArray},
        {"count", historyArray.size()}
    });
}

QString WebServer::handleDeleteGraph(const QJsonObject &data, const QString &sessionId)
{
    int graphId = data["graphId"].toInt();

    logError("DELETE", QString("Удаление графика ID: %1, сессия: %2").arg(graphId).arg(sessionId),
             "handleDeleteGraph");

    if (sessionId.isEmpty()) {
        logError("AUTH", "Отсутствует sessionId", "handleDeleteGraph::noSession");
        return generateJsonResponse({{"success", false}, {"error", "Not logged in"}});
    }

    QString username;
    if (!validateSession(sessionId, username)) {
        logError("AUTH", QString("Невалидная сессия: %1").arg(sessionId), "handleDeleteGraph::invalidSession");
        return generateJsonResponse({{"success", false}, {"error", "Invalid session"}});
    }

    QSqlQuery userQuery;
    userQuery.prepare("SELECT id FROM users WHERE username = :username");
    userQuery.bindValue(":username", username);

    if (!userQuery.exec() || !userQuery.next()) {
        logError("DATABASE", "Пользователь не найден", "handleDeleteGraph::userNotFound");
        return generateJsonResponse({{"success", false}, {"error", "User not found"}});
    }

    int userId = userQuery.value(0).toInt();
    QSqlQuery deleteQuery;
    deleteQuery.prepare("DELETE FROM graphs WHERE id = :id AND user_id = :user_id");
    deleteQuery.bindValue(":id", graphId);
    deleteQuery.bindValue(":user_id", userId);

    if (!deleteQuery.exec()) {
        logError("DATABASE", QString("Ошибка удаления графика: %1")
                                 .arg(deleteQuery.lastError().text()),
                 "handleDeleteGraph::deleteQuery");
        return generateJsonResponse({{"success", false}, {"error", "Delete failed: " + deleteQuery.lastError().text()}});
    }

    logError("INFO", QString("График ID:%1 успешно удален для пользователя %2").arg(graphId).arg(username),
             "handleDeleteGraph::success");

    return generateJsonResponse({
        {"success", true},
        {"message", "Graph deleted successfully"}
    });
}

QString WebServer::handleClearHistory(const QString &sessionId)
{
    logError("CLEAR", QString("Очистка истории для сессии: %1").arg(sessionId), "handleClearHistory");

    if (sessionId.isEmpty()) {
        logError("AUTH", "Отсутствует sessionId", "handleClearHistory::noSession");
        return generateJsonResponse({{"success", false}, {"error", "Not logged in"}});
    }

    QString username;
    if (!validateSession(sessionId, username)) {
        logError("AUTH", QString("Невалидная сессия: %1").arg(sessionId), "handleClearHistory::invalidSession");
        return generateJsonResponse({{"success", false}, {"error", "Invalid session"}});
    }

    QSqlQuery userQuery;
    userQuery.prepare("SELECT id FROM users WHERE username = :username");
    userQuery.bindValue(":username", username);

    if (!userQuery.exec() || !userQuery.next()) {
        logError("DATABASE", "Пользователь не найден", "handleClearHistory::userNotFound");
        return generateJsonResponse({{"success", false}, {"error", "User not found"}});
    }

    int userId = userQuery.value(0).toInt();

    QSqlQuery deleteQuery;
    deleteQuery.prepare("DELETE FROM graphs WHERE user_id = :user_id");
    deleteQuery.bindValue(":user_id", userId);

    if (!deleteQuery.exec()) {
        logError("DATABASE", QString("Ошибка очистки истории: %1")
                                 .arg(deleteQuery.lastError().text()),
                 "handleClearHistory::deleteQuery");
        return generateJsonResponse({{"success", false}, {"error", "Clear failed: " + deleteQuery.lastError().text()}});
    }

    logError("INFO", QString("История очищена для пользователя %1").arg(username),
             "handleClearHistory::success");

    return generateJsonResponse({
        {"success", true},
        {"message", "All history cleared successfully"}
    });
}

QString WebServer::handleLogout(QTcpSocket *client)
{
    QString clientInfo = client ? QString("%1:%2").arg(client->peerAddress().toString()).arg(client->peerPort()) : "unknown";

    logError("LOGOUT", QString("Выход пользователя: %1").arg(clientInfo), "handleLogout");

    clientSessions.remove(client);

    logError("INFO", "Пользователь вышел из системы", "handleLogout::success");

    return generateJsonResponse({
        {"success", true},
        {"message", "Logged out successfully"}
    });
}
QString WebServer::generateJsonResponse(const QJsonObject &json)
{
    QJsonDocument doc(json);
    QString jsonStr = QString::fromUtf8(doc.toJson());

    return "HTTP/1.1 200 OK\r\n"
           "Content-Type: application/json\r\n"
           "Access-Control-Allow-Origin: *\r\n"
           "Connection: close\r\n"
           "\r\n" + jsonStr;
}

QString WebServer::handleCalculate(const QJsonObject &data)
{
    QString expression = data["expression"].toString();
    double from = data["from"].toDouble(-5.0);
    double to = data["to"].toDouble(5.0);
    int points = data["points"].toInt(100);

    logError("CALCULATE", QString("Вычисление функции: %1, диапазон: [%2, %3], точек: %4")
                              .arg(expression).arg(from).arg(to).arg(points),
             "handleCalculate");

    if (expression.isEmpty()) {
        logError("VALIDATION", "Пустое выражение", "handleCalculate::emptyExpression");
        return generateJsonResponse({{"success", false}, {"error", "Пустое выражение"}});
    }

    if (from >= to) {
        logError("VALIDATION", QString("Неверный диапазон: from=%1, to=%2").arg(from).arg(to),
                 "handleCalculate::invalidRange");
        return generateJsonResponse({{"success", false}, {"error", "Неверный диапазон"}});
    }

    if (points < 10 || points > 10000) {
        logError("VALIDATION", QString("Некорректное количество точек: %1").arg(points),
                 "handleCalculate::invalidPoints");
        return generateJsonResponse({{"success", false}, {"error", "Количество точек должно быть от 10 до 10000"}});
    }

    MathParser parser;
    QString error;

    if (!parser.validate(expression, error)) {
        if (error.startsWith("Ошибка: ")) {
            error = error.mid(8);
        }

        logError("PARSER", QString("Ошибка валидации выражения '%1': %2").arg(expression).arg(error),
                 "handleCalculate::validation");
        return generateJsonResponse({{"success", false}, {"error", error}});
    }

    QString exprLower = expression.toLower();
    bool isTan = exprLower.contains("tan") || exprLower.contains("tg");
    bool isCot = exprLower.contains("cot") || exprLower.contains("ctg");
    bool hasAsymptotes = isTan || isCot;

    if (hasAsymptotes) {
        points = std::min(points * 2, 2000);
    }

    QJsonArray pointsArray;
    double step = (to - from) / (points - 1);
    int validPoints = 0;

    double prevY = 0;
    bool prevValid = false;

    for (int i = 0; i < points; i++) {
        double x = from + i * step;
        double y = 0;
        bool pointValid = false;

        try {
            y = parser.evaluate(expression, x);

            if (hasAsymptotes) {
                if (isTan) {
                    double remainder = std::fmod(x + M_PI/2, M_PI);
                    if (std::abs(remainder) < 1e-6 || std::abs(remainder - M_PI) < 1e-6) {
                        QJsonObject point;
                        point["x"] = x;
                        point["y"] = QJsonValue::Null;
                        pointsArray.append(point);
                        prevValid = false;
                        continue;
                    }
                }

                if (isCot) {
                    double remainder = std::fmod(x, M_PI);
                    if (std::abs(remainder) < 1e-6) {
                        QJsonObject point;
                        point["x"] = x;
                        point["y"] = QJsonValue::Null;
                        pointsArray.append(point);
                        prevValid = false;
                        continue;
                    }
                }

                if (std::abs(y) > 100.0) {
                    y = (y > 0) ? 100.0 : -100.0;
                }
            }

            if (!std::isnan(y) && std::isfinite(y)) {
                pointValid = true;
            }
        } catch (const std::exception &e) {
            logError("CALCULATION", QString("Ошибка вычисления в точке x=%1: %2").arg(x).arg(e.what()),
                     "handleCalculate::evaluation");
        }

        if (pointValid) {
            QJsonObject point;
            point["x"] = x;
            point["y"] = y;
            pointsArray.append(point);
            validPoints++;
            prevY = y;
            prevValid = true;
        } else if (prevValid) {
            QJsonObject point;
            point["x"] = x;
            point["y"] = QJsonValue::Null;
            pointsArray.append(point);
            prevValid = false;
        }
    }

    if (validPoints == 0) {
        logError("CALCULATION", QString("Не удалось вычислить ни одной точки для выражения: %1").arg(expression),
                 "handleCalculate::noValidPoints");
        return generateJsonResponse({
            {"success", false},
            {"error", "Не удалось вычислить ни одной точки для выражения: " + expression}
        });
    }

    logError("INFO", QString("Вычисление завершено: выражение=%1, валидных точек=%2/%3")
                         .arg(expression).arg(validPoints).arg(points),
             "handleCalculate::success");

    return generateJsonResponse({
        {"success", true},
        {"expression", expression},
        {"pointsCount", validPoints},
        {"points", pointsArray},
        {"hasAsymptotes", hasAsymptotes}
    });
}

QString WebServer::handleDerivative(const QJsonObject &data)
{
    QString expression = data["expression"].toString();
    double from = data["from"].toDouble(-5.0);
    double to = data["to"].toDouble(5.0);
    int points = data["points"].toInt(100);
    double h = data["h"].toDouble(1e-5);

    logError("DERIVATIVE", QString("Вычисление производной: %1, диапазон: [%2, %3], точек: %4, шаг: %5")
                               .arg(expression).arg(from).arg(to).arg(points).arg(h),
             "handleDerivative");

    if (expression.isEmpty()) {
        logError("VALIDATION", "Пустое выражение для производной", "handleDerivative::emptyExpression");
        return generateJsonResponse({{"success", false}, {"error", "Пустое выражение"}});
    }

    if (from >= to) {
        logError("VALIDATION", QString("Неверный диапазон: from=%1, to=%2").arg(from).arg(to),
                 "handleDerivative::invalidRange");
        return generateJsonResponse({{"success", false}, {"error", "Неверный диапазон"}});
    }

    if (points < 10 || points > 10000) {
        logError("VALIDATION", QString("Некорректное количество точек: %1").arg(points),
                 "handleDerivative::invalidPoints");
        return generateJsonResponse({{"success", false}, {"error", "Количество точек должно быть от 10 до 10000"}});
    }

    if (h <= 0) {
        h = 1e-5;
        logError("WARNING", QString("Корректировка шага дифференцирования до %1").arg(h),
                 "handleDerivative::stepCorrection");
    }

    MathParser parser;
    QString error;

    if (!parser.validate(expression, error)) {
        if (error.startsWith("Ошибка: ")) {
            error = error.mid(8);
        }

        logError("PARSER", QString("Ошибка валидации выражения '%1': %2").arg(expression).arg(error),
                 "handleDerivative::validation");
        return generateJsonResponse({{"success", false}, {"error", error}});
    }

    QVector<QPointF> derivativePoints = parser.calculateDerivative(expression, from, to, points, h);

    if (derivativePoints.isEmpty()) {
        logError("CALCULATION", QString("Не удалось вычислить производную для выражения: %1").arg(expression),
                 "handleDerivative::noPoints");
        return generateJsonResponse({
            {"success", false},
            {"error", "Не удалось вычислить производную для выражения: " + expression}
        });
    }

    QJsonArray pointsArray;
    int validPoints = 0;

    for (const QPointF &point : derivativePoints) {
        QJsonObject jsonPoint;
        jsonPoint["x"] = point.x();

        if (std::isnan(point.y())) {
            jsonPoint["y"] = QJsonValue::Null;
        } else {
            jsonPoint["y"] = point.y();
            validPoints++;
        }

        pointsArray.append(jsonPoint);
    }

    logError("INFO", QString("Производная вычислена: выражение=%1, валидных точек=%2/%3")
                         .arg(expression).arg(validPoints).arg(points),
             "handleDerivative::success");

    return generateJsonResponse({
        {"success", true},
        {"expression", expression},
        {"derivative", "f'(x) ≈ Δy/Δx"},
        {"pointsCount", validPoints},
        {"points", pointsArray},
        {"method", "central_difference"},
        {"step", h}
    });
}
