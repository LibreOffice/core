/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <QtInstanceTextView.hxx>
#include <QtInstanceTextView.moc>

#include <vcl/qt/QtUtils.hxx>

#include <QtGui/QTextCursor>
#include <QtWidgets/QScrollBar>

QtInstanceTextView::QtInstanceTextView(QPlainTextEdit* pTextEdit)
    : QtInstanceTextWidget(pTextEdit)
    , m_pTextEdit(pTextEdit)
{
    assert(m_pTextEdit);

    connect(m_pTextEdit, &QPlainTextEdit::cursorPositionChanged, this,
            &QtInstanceTextView::handleCursorPositionChanged);
    connect(m_pTextEdit, &QPlainTextEdit::textChanged, this,
            &QtInstanceTextView::handleTextChanged);

    if (QScrollBar* pVerticalScrollBar = m_pTextEdit->verticalScrollBar())
        connect(pVerticalScrollBar, &QScrollBar::valueChanged, this,
                &QtInstanceTextView::handleVerticalScrollValueChanged);
}

void QtInstanceTextView::do_set_text(const OUString& rText)
{
    SolarMutexGuard g;
    GetQtInstance().RunInMainThread([&] { m_pTextEdit->setPlainText(toQString(rText)); });
}

OUString QtInstanceTextView::get_text() const
{
    SolarMutexGuard g;
    OUString sText;
    GetQtInstance().RunInMainThread([&] { sText = toOUString(m_pTextEdit->toPlainText()); });
    return sText;
}

void QtInstanceTextView::do_set_position(int nCursorPos)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            QTextCursor aCursor = m_pTextEdit->textCursor();
            aCursor.setPosition(nCursorPos);
            m_pTextEdit->setTextCursor(aCursor);
        });
}

int QtInstanceTextView::get_position() const
{
    SolarMutexGuard g;

    int nCursorPos = -1;
    GetQtInstance().RunInMainThread([&] { nCursorPos = m_pTextEdit->textCursor().position(); });

    return nCursorPos;
}

void QtInstanceTextView::do_select_region(int nStartPos, int nEndPos)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            if (nEndPos == -1)
                nEndPos = m_pTextEdit->toPlainText().length();

            QTextCursor aCursor = m_pTextEdit->textCursor();
            aCursor.setPosition(nStartPos);
            aCursor.setPosition(nEndPos, QTextCursor::KeepAnchor);
            m_pTextEdit->setTextCursor(aCursor);
        });
}

bool QtInstanceTextView::get_selection_bounds(int& rStartPos, int& rEndPos)
{
    SolarMutexGuard g;

    bool bHasSelection = false;
    GetQtInstance().RunInMainThread(
        [&]
        {
            QTextCursor aCursor = m_pTextEdit->textCursor();
            bHasSelection = aCursor.hasSelection();
            rStartPos = aCursor.selectionStart();
            rEndPos = aCursor.selectionEnd();
        });

    return bHasSelection;
}

void QtInstanceTextView::do_replace_selection(const OUString& rText)
{
    SolarMutexGuard g;
    GetQtInstance().RunInMainThread([&] { m_pTextEdit->insertPlainText(toQString(rText)); });
}

void QtInstanceTextView::set_editable(bool bEditable)
{
    SolarMutexGuard g;
    GetQtInstance().RunInMainThread([&] { m_pTextEdit->setReadOnly(!bEditable); });
}

bool QtInstanceTextView::get_editable() const
{
    SolarMutexGuard g;
    bool bEditable = false;
    GetQtInstance().RunInMainThread([&] { bEditable = !m_pTextEdit->isReadOnly(); });

    return bEditable;
}

void QtInstanceTextView::set_monospace(bool bMonospace)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            m_pTextEdit->setFont(bMonospace ? QFontDatabase::systemFont(QFontDatabase::FixedFont)
                                            : QApplication::font());
        });
}

void QtInstanceTextView::set_max_length(int) { assert(false && "Not implemented yet"); }

bool QtInstanceTextView::can_move_cursor_with_up() const
{
    assert(false && "Not implemented yet");
    return false;
}

bool QtInstanceTextView::can_move_cursor_with_down() const
{
    assert(false && "Not implemented yet");
    return false;
}

void QtInstanceTextView::set_alignment(TxtAlign) { assert(false && "Not implemented yet"); }

int QtInstanceTextView::vadjustment_get_value() const
{
    SolarMutexGuard g;

    int nValue = -1;
    GetQtInstance().RunInMainThread(
        [&]
        {
            if (QScrollBar* pVerticalScrollBar = m_pTextEdit->verticalScrollBar())
                nValue = pVerticalScrollBar->value() - vadjustment_get_page_size();
        });

    return nValue;
}

int QtInstanceTextView::vadjustment_get_upper() const
{
    SolarMutexGuard g;

    int nUpper = -1;
    GetQtInstance().RunInMainThread(
        [&]
        {
            if (QScrollBar* pVerticalScrollBar = m_pTextEdit->verticalScrollBar())
                nUpper = pVerticalScrollBar->maximum();
        });

    return nUpper;
}

int QtInstanceTextView::vadjustment_get_page_size() const
{
    SolarMutexGuard g;

    int nPageSize = 0;
    GetQtInstance().RunInMainThread(
        [&]
        {
            if (QScrollBar* pVerticalScrollBar = m_pTextEdit->verticalScrollBar())
                nPageSize = pVerticalScrollBar->pageStep();
        });

    return nPageSize;
}

void QtInstanceTextView::vadjustment_set_value(int nValue)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            if (QScrollBar* pVerticalScrollBar = m_pTextEdit->verticalScrollBar())
                pVerticalScrollBar->setValue(nValue + vadjustment_get_page_size());
        });
}

void QtInstanceTextView::handleCursorPositionChanged()
{
    SolarMutexGuard aGuard;
    signal_cursor_position();
}

void QtInstanceTextView::handleTextChanged()
{
    SolarMutexGuard aGuard;
    signal_changed();
}

void QtInstanceTextView::handleVerticalScrollValueChanged()
{
    SolarMutexGuard aGuard;
    signal_vadjustment_value_changed();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
