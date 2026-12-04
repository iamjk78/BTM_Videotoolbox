#pragma once

#include <QDialog>

// Dialog "Kontakt" na launcheru — odkazy pro nahlášení chyby nebo nápadu na
// zlepšení: e-mail (otevře výchozí poštovní program přes mailto:) a GitHub
// Issues. Appka sama žádnou poštu neodesílá a nedrží žádné přihlašovací údaje.
class ContactDialog : public QDialog {
    Q_OBJECT

public:
    explicit ContactDialog(QWidget *parent = nullptr);

private slots:
    void onWriteEmail();
    void onOpenIssues();
};
