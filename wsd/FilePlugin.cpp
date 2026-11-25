/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * The file plugin that passes every document through unchanged and allows every user.
 */

#include <config.h>

#include "FilePlugin.hpp"

#include <common/FileUtil.hpp>
#include <net/Socket.hpp>

namespace FilePlugin
{
namespace
{
Access copyFile(const std::string& input, const std::string& output)
{
    return FileUtil::copy(input, output, /*log=*/true, /*throw_on_error=*/false) ? Access::Allowed
                                                                                 : Access::Failed;
}

/// Owns the function that takes the answer.
class PendingQuestion final : public Question
{
public:
    explicit PendingQuestion(std::function<void(Access)> onAnswer)
        : _onAnswer(std::make_shared<std::function<void(Access)>>(std::move(onAnswer)))
    {
    }

    std::weak_ptr<std::function<void(Access)>> answer() const { return _onAnswer; }

private:
    const std::shared_ptr<std::function<void(Access)>> _onAnswer;
};

/// Answers with access from poll, so that the answer comes after the caller returns.
std::unique_ptr<Question> answerLater(Access access, const std::shared_ptr<SocketPoll>& poll,
                                      std::function<void(Access)> onAnswer)
{
    auto question = std::make_unique<PendingQuestion>(std::move(onAnswer));
    poll->addCallback(
        [answer = question->answer(), access]()
        {
            if (const std::shared_ptr<std::function<void(Access)>> answerFunction = answer.lock())
                (*answerFunction)(access);
        });
    return question;
}
} // namespace

bool isEnabled() { return false; }

std::optional<std::string> documentName(const std::string& wopiBaseFileName)
{
    return wopiBaseFileName;
}

std::unique_ptr<Question> checkAccess(const Authorization& /*auth*/,
                                      const std::string& /*fileFromWopi*/,
                                      const std::shared_ptr<SocketPoll>& poll,
                                      std::function<void(Access)> onAnswer)
{
    return answerLater(Access::Allowed, poll, std::move(onAnswer));
}

Access openFile(const Authorization& /*auth*/, const std::string& fileFromWopi,
                const std::string& localFile)
{
    return copyFile(fileFromWopi, localFile);
}

std::unique_ptr<Question> saveFile(const Authorization& /*auth*/, const std::string& localFile,
                                   const std::string& fileToWopi,
                                   const std::string& /*originalFromWopi*/,
                                   const std::string& /*wopiBaseFileName*/,
                                   const std::shared_ptr<SocketPoll>& poll,
                                   std::function<void(Access)> onSaved)
{
    return answerLater(copyFile(localFile, fileToWopi), poll, std::move(onSaved));
}
} // namespace FilePlugin

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
