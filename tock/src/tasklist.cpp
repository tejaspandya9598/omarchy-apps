#include "tasklist.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

TaskList::TaskList(const QString &path, QObject *parent) : QAbstractListModel(parent), m_path(path) { load(); }

QString TaskList::defaultPath() {
    if (const QString path = qEnvironmentVariable("TOCK_TASKS"); !path.isEmpty())
        return path;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/tock/tasks.json";
}

int TaskList::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QVariant TaskList::data(const QModelIndex &index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Task &task = m_tasks.at(index.row());
    switch (role) {
    case TextRole:
        return task.text;
    case DoneRole:
        return task.done;
    default:
        return {};
    }
}

QHash<int, QByteArray> TaskList::roleNames() const { return {{TextRole, "text"}, {DoneRole, "done"}}; }

void TaskList::add(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;
    beginInsertRows({}, count(), count());
    m_tasks.append({trimmed, false});
    endInsertRows();
    emit countChanged();
    save();
}

void TaskList::rename(int row, const QString &text) {
    const QString trimmed = text.trimmed();
    if (row < 0 || row >= count() || trimmed.isEmpty() || trimmed == m_tasks[row].text)
        return;
    m_tasks[row].text = trimmed;
    emit dataChanged(index(row), index(row), {TextRole});
    save();
}

void TaskList::toggle(int row) {
    if (row < 0 || row >= count())
        return;
    m_tasks[row].done = !m_tasks[row].done;
    emit dataChanged(index(row), index(row), {DoneRole});
    save();
}

void TaskList::remove(int row) {
    if (row < 0 || row >= count())
        return;
    beginRemoveRows({}, row, row);
    m_tasks.removeAt(row);
    endRemoveRows();
    emit countChanged();
    save();
}

// Ticked tasks are written with the rest, so they stay ticked if the list is
// saved again this session, and are dropped here on the next launch.
void TaskList::load() {
    QFile file(m_path);
    if (!file.exists())
        return;
    QJsonParseError parsed;
    const QJsonDocument document =
        file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll(), &parsed) : QJsonDocument();
    if (!document.isArray()) {
        m_readError = true;
        return;
    }
    for (const QJsonValue &value : document.array()) {
        const QJsonObject task = value.toObject();
        const QString text = task.value("text").toString().trimmed();
        if (!text.isEmpty() && !task.value("done").toBool())
            m_tasks.append({text, false});
    }
}

void TaskList::save() {
    // A file that couldn't be read may still hold the user's tasks.
    if (m_readError)
        return;
    QJsonArray array;
    for (const Task &task : std::as_const(m_tasks))
        array.append(QJsonObject{{"text", task.text}, {"done", task.done}});

    QSaveFile file(m_path);
    // Without this, a folder it can't make a temp file in would have the list
    // truncated and rewritten in place.
    file.setDirectWriteFallback(false);
    const bool saved = QDir().mkpath(QFileInfo(m_path).absolutePath()) && file.open(QIODevice::WriteOnly)
                       && file.write(QJsonDocument(array).toJson()) >= 0 && file.commit();
    if (saved != !m_saveError) {
        m_saveError = !saved;
        emit saveErrorChanged();
    }
}
