/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <common/StateEnum.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Authorization;
class SocketPoll;

/// A file plugin is a separate program, provided by an installed package, that sits between WOPI
/// and the kit.
/// It can change the bytes of a document, for example to decrypt and encrypt it.
/// It also decides whether each user may have the document.
namespace FilePlugin
{
bool isEnabled();

/// ReadOnly: the user may read the document, but not change it.
/// Refused: the user may not open the document, or may not save it.
/// Failed: the plugin could not answer.
STATE_ENUM(Access, Allowed, ReadOnly, Refused, Failed);

/// A change of the security label inside a document, as the kit reports it.
struct SecurityLabelChange
{
    std::string action; ///< applied, changed or removed.
    std::string oldClassification; ///< Empty when the document had no label.
    std::string classification; ///< Empty when the label was removed.
    std::string oldMarking;
    std::string marking;
    /// The labels before and after the change, as the JSON objects that the kit sends, with the
    /// classification and the categories. {} for no label, and empty when the kit sent none.
    std::string oldLabel;
    std::string label;
};

/// A question that the plugin has not answered yet. Destroying it withdraws the question, and
/// the answer is then not given.
class Question
{
public:
    virtual ~Question() = default;
};

/// Whether the plugin has a sign-in, which it can ask of a session before it gets a document.
bool needsSignIn();

/// Whether the plugin takes the "label" command, which decides about a new security label.
bool checksLabels();

/// Where a user's sign-in window goes, and what the plugin needs again to finish the sign-in.
struct SignInWindow
{
    std::string url;
    std::string pending;
    bool needed = true; ///< False when the document needs no sign-in, with url and pending empty.
};

/// Starts a sign-in for the user. The identity provider sends the sign-in window back to redirect
/// with state as its state parameter. userId is the user of the WOPI host, and wopiBaseFileName
/// the name of the document in storage.
/// onStarted gets the answer later, in the thread of poll, while the returned Question lives.
[[nodiscard]] std::unique_ptr<Question>
startSignIn(const Authorization& auth, const std::string& redirect, const std::string& state,
            const std::string& userId, const std::string& wopiBaseFileName,
            const std::shared_ptr<SocketPoll>& poll,
            std::function<void(Access, const SignInWindow&)> onStarted);

/// Finishes the sign-in that the identity provider sent back with callbackQuery, whose pending
/// came from startSignIn. Allowed gives auth the plugin's credential for the user. Refused when
/// the user who signed in is not userId, the user of the WOPI host.
/// onFinished gets the answer later, in the thread of poll, while the returned Question lives.
[[nodiscard]] std::unique_ptr<Question>
finishSignIn(const Authorization& auth, const std::string& pending,
             const std::string& callbackQuery, const std::string& userId,
             const std::shared_ptr<SocketPoll>& poll, std::function<void(Access)> onFinished);

/// The extensions of documents that only the plugin opens, such as encrypted ones. Empty without a
/// working plugin.
std::vector<std::string> documentExtensions();

/// Returns the filename that the kit loads the document by.
/// An encrypted document may have an extra extension in wopiBaseFileName.
/// Returns nothing when the plugin failed.
std::optional<std::string> documentName(const std::string& wopiBaseFileName);

/// Asks whether the user may join the document, which another user opened.
/// onAnswer gets the answer later, in the thread of poll, while the returned Question lives.
[[nodiscard]] std::unique_ptr<Question>
checkAccess(const Authorization& auth, const std::string& fileFromWopi,
            const std::shared_ptr<SocketPoll>& poll, std::function<void(Access)> onAnswer);

/// Makes localFile, which the kit loads, from fileFromWopi.
Access openFile(const Authorization& auth, const std::string& fileFromWopi,
                const std::string& localFile);

/// Makes fileToWopi from localFile, which the kit saved.
/// onSaved gets the answer later, in the thread of poll, while the returned Question lives.
/// @param originalFromWopi the file that WOPI has now, so that fileToWopi can be made the same
/// way, for example with the same classification. Empty when there is none.
/// @param wopiBaseFileName the name of the file at WOPI, which is the new one for a rename or a
/// Save As.
[[nodiscard]] std::unique_ptr<Question>
saveFile(const Authorization& auth, const std::string& localFile, const std::string& fileToWopi,
         const std::string& originalFromWopi, const std::string& wopiBaseFileName,
         const std::shared_ptr<SocketPoll>& poll, std::function<void(Access)> onSaved);

/// Tells the plugin that the user changed the security label inside the document that storage
/// calls wopiBaseFileName.
/// onAnswer gets the answer later, in the thread of poll, while the returned Question lives.
/// Returns null, and runs nothing, when the plugin does not take the "label" command.
[[nodiscard]] std::unique_ptr<Question>
labelChanged(const Authorization& auth, const std::string& wopiBaseFileName,
             const SecurityLabelChange& change, const std::shared_ptr<SocketPoll>& poll,
             std::function<void(Access)> onAnswer);
} // namespace FilePlugin

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
