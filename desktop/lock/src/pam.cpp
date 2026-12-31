#include "pam.h"

#include "logging.h"

#include <security/pam_appl.h>

#include <cstdlib>
#include <cstring>

namespace {

// PAM's questions: each one that is not to be seen gets the password. There
// is nobody to ask anything else.
int converse(int count, const pam_message **messages, pam_response **responses, void *data)
{
    if (count <= 0 || count > PAM_MAX_NUM_MSG)
        return PAM_CONV_ERR;
    auto *answers = static_cast<pam_response *>(std::calloc(size_t(count), sizeof(pam_response)));
    if (!answers)
        return PAM_BUF_ERR;
    int result = PAM_SUCCESS;
    for (int i = 0; i < count && result == PAM_SUCCESS; ++i) {
        switch (messages[i]->msg_style) {
        case PAM_PROMPT_ECHO_OFF:
            // PAM wipes and frees it.
            answers[i].resp = strdup(static_cast<const Secret *>(data)->bytes().constData());
            if (!answers[i].resp)
                result = PAM_BUF_ERR;
            break;
        case PAM_TEXT_INFO:
        case PAM_ERROR_MSG:
            break;
        default:
            result = PAM_CONV_ERR;
        }
    }
    if (result != PAM_SUCCESS) {
        for (int i = 0; i < count; ++i) {
            if (answers[i].resp) {
                explicit_bzero(answers[i].resp, std::strlen(answers[i].resp));
                std::free(answers[i].resp);
            }
        }
        std::free(answers);
        return result;
    }
    *responses = answers;
    return PAM_SUCCESS;
}

} // namespace

PasswordCheck::Answer askPam(const char *service, const char *user, const Secret &secret, const char *folder)
{
    // C strings end at a zero: what follows one would not be checked.
    if (secret.bytes().contains('\0'))
        return PasswordCheck::Wrong;
    const pam_conv conversation = {converse, const_cast<Secret *>(&secret)};
    pam_handle_t *pam = nullptr;
    int result = pam_start_confdir(service, user, &conversation, folder, &pam);
    if (result != PAM_SUCCESS) {
        qCWarning(lcLock) << "lock: PAM does not start -" << pam_strerror(pam, result);
        // It may have been made before the fault.
        if (pam)
            pam_end(pam, result);
        return PasswordCheck::Failed;
    }
    result = pam_authenticate(pam, 0);
    PasswordCheck::Answer answer = PasswordCheck::Failed;
    switch (result) {
    case PAM_SUCCESS:
        answer = PasswordCheck::Right;
        break;
    case PAM_AUTH_ERR:
    case PAM_MAXTRIES:
    case PAM_USER_UNKNOWN:
        answer = PasswordCheck::Wrong;
        break;
    default:
        qCWarning(lcLock) << "lock: PAM cannot check the password -" << pam_strerror(pam, result);
    }
    pam_end(pam, result);
    return answer;
}
