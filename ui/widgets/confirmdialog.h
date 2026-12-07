#ifndef CONFIRMDIALOG_H
#define CONFIRMDIALOG_H

#include <QString>

class QWidget;

bool confirmAction(QWidget* parent,
                   const QString& title,
                   const QString& message,
                   const QString& confirmText);

#endif // CONFIRMDIALOG_H
