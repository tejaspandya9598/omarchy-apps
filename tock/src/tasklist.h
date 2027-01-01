#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>

// The to-do list above the timer: tasks the user adds and ticks off, saved
// to a file after every change. A task ticked in one session is gone in the
// next, so the list carries only what is left to do.
class TaskList : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString path READ path CONSTANT)
    // The file exists but isn't a task list. It is left as it is, and the
    // list isn't saved over it.
    Q_PROPERTY(bool readError READ readError CONSTANT)
    Q_PROPERTY(bool saveError READ saveError NOTIFY saveErrorChanged)

public:
    enum Role { TextRole = Qt::UserRole + 1, DoneRole };

    explicit TaskList(const QString &path, QObject *parent = nullptr);

    // $TOCK_TASKS when set, so a test or a look at the window never touches
    // the user's list; otherwise ~/.local/share/tock/tasks.json.
    static QString defaultPath();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_tasks.size()); }
    QString path() const { return m_path; }
    bool readError() const { return m_readError; }
    bool saveError() const { return m_saveError; }

    Q_INVOKABLE void add(const QString &text);
    Q_INVOKABLE void rename(int row, const QString &text);
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void remove(int row);

signals:
    void countChanged();
    void saveErrorChanged();

private:
    struct Task {
        QString text;
        bool done = false;
    };

    void load();
    void save();

    QString m_path;
    QList<Task> m_tasks;
    bool m_readError = false;
    bool m_saveError = false;
};
