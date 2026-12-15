# Uploading when a user's credential stops working

coolwsd uploads a document as one of the users who have it open. For that, it uses one or two
credentials of the user: the one from the WOPI host, normally an access token, and also the
file plugin's credential when a file plugin gives the user one. They come from elsewhere, and
coolwsd cannot renew them.

When a credential stops working, coolwsd stops uploading as that user and asks for a new one.
For the access token it sends "tokenexpired", and the host's page supplies a new token without
the user noticing. The file plugin withdraws its credential by refusing an upload with
"signin=again". coolwsd then sends "signin: <address> again", and the user signs in again in a
page that is shown over the document.

The document holds the edits of all its users. So while one user has no working credential,
the document is uploaded as any other user who can upload. When the new credential arrives,
the document is uploaded as that user if it is still not in storage. If none arrives in time,
that user is told that the save failed, also only if the document is still not in storage.

DocumentBroker::canUploadWith is the one place that says whether a session can upload. If a
case seems to need a new member in DocumentBroker that remembers what happened earlier, check
first whether canUploadWith already gives the answer.

A refusal that is not about a credential is handled differently. After a 428 from the host, or
after the file plugin exits with 77 and no "signin=again", coolwsd does not send that file
again. But it will upload the file at the next save as usual.

The sign-in before a document loads is separate. That session is not in the document until
its user has signed in.
