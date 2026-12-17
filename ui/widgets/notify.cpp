// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "notify.h"

#include "toast.h"

void notifyError(QWidget* anchor, const QString& title, const QString& text)
{
    Toast::show(anchor, Toast::Error, title, text, 3500);
}

void notifyWarning(QWidget* anchor, const QString& title, const QString& text)
{
    Toast::show(anchor, Toast::Warning, title, text, 4000);
}

void notifySuccess(QWidget* anchor, const QString& title, const QString& text)
{
    Toast::show(anchor, Toast::Success, title, text, 2500);
}
