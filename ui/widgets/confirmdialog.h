#ifndef CONFIRMDIALOG_H
#define CONFIRMDIALOG_H

#include <QString>

class QWidget;

bool confirmAction(QWidget* parent,
                   const QString& title,
                   const QString& message,
                   const QString& confirmText);

void showInformationDialog(QWidget* parent, const QString& title, const QString& richText);

#endif // CONFIRMDIALOG_H
