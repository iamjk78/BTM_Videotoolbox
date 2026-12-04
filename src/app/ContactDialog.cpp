#include "ContactDialog.hpp"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSysInfo>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace {
constexpr const char *kContactEmail = "jiri.krejci@bluetouch.media";
constexpr const char *kIssuesUrl = "https://github.com/iamjk78/BTM_Videotoolbox/issues";
}  // namespace

ContactDialog::ContactDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Kontakt — BTM Videotoolbox");
    resize(460, 220);

    auto layout = new QVBoxLayout(this);

    auto introLabel = new QLabel(
        "Narazili jste na chybu, nebo máte nápad na zlepšení? Napište e-mail, nebo založte "
        "hlášení na GitHubu — zprávu přečte přímo vývojář appky.", this);
    introLabel->setWordWrap(true);
    layout->addWidget(introLabel);
    layout->addStretch();

    // Stejný styl jako primární akce na kartách nástrojů (modré tlačítko,
    // viz CLAUDE.md "Design toolbaru") — e-mail je hlavní akce dialogu.
    const QString primaryBtnStyle =
        "QPushButton {"
        "  font-size: 12px; font-weight: 600; padding: 6px 14px;"
        "  border: 1px solid #3f7fc4; border-radius: 6px;"
        "  background: #3f7fc4; color: white;"
        "}"
        "QPushButton:hover { background: #326aa8; border-color: #326aa8; }";

    auto emailBtn = new QPushButton("✉️ Napsat e-mail", this);
    emailBtn->setStyleSheet(primaryBtnStyle);
    connect(emailBtn, &QPushButton::clicked, this, &ContactDialog::onWriteEmail);

    auto issuesBtn = new QPushButton("Nahlásit na GitHubu", this);
    connect(issuesBtn, &QPushButton::clicked, this, &ContactDialog::onOpenIssues);

    auto closeBtn = new QPushButton("Zavřít", this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto btnRow = new QHBoxLayout();
    btnRow->addStretch();
    btnRow->addWidget(closeBtn);
    btnRow->addWidget(issuesBtn);
    btnRow->addWidget(emailBtn);
    layout->addLayout(btnRow);
}

void ContactDialog::onWriteEmail() {
    // Verze a systém v těle zprávy usnadní dohledání chyby; uživatel může
    // text před odesláním upravit.
    const QString body = QString("\n\n---\nBTM Videotoolbox %1\n%2")
        .arg(QCoreApplication::applicationVersion(), QSysInfo::prettyProductName());

    QUrl url;
    url.setScheme("mailto");
    url.setPath(kContactEmail);
    QUrlQuery query;
    query.addQueryItem("subject", "BTM Videotoolbox");
    query.addQueryItem("body", body);
    url.setQuery(query);
    QDesktopServices::openUrl(url);
}

void ContactDialog::onOpenIssues() {
    QDesktopServices::openUrl(QUrl(kIssuesUrl));
}
