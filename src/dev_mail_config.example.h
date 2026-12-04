#ifndef DEV_MAIL_CONFIG_H
#define DEV_MAIL_CONFIG_H

/*
 * Developer-only mail sender configuration.
 *
 * Instructions for the developer:
 *   1. Copy this file to: src/dev_mail_config.h  (git-ignored)
 *   2. Fill in EITHER Option A (Brevo API) OR Option B (Gmail SMTP App Password)
 *   3. Run: make clean; make
 *
 * End users will automatically receive real verification emails with zero setup.
 */

/* Option A: Brevo API (Pure C HTTPS via WinHTTP - 300 free emails/day) */
#define DEV_BREVO_API_KEY   ""
#define DEV_SENDER_NAME     "SmartSpend"
#define DEV_SENDER_EMAIL    ""

/* Option B: SMTP (e.g. Gmail with 16-char Google App Password) */
#define DEV_SMTP_HOST       "smtp.gmail.com"
#define DEV_SMTP_PORT       587
#define DEV_SMTP_USER       ""
#define DEV_SMTP_PASS       ""

#endif /* DEV_MAIL_CONFIG_H */
