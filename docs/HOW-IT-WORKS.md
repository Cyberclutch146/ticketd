# How ticketd works

This page explains the ticket site in everyday language. You don't need to know anything about programming.

**Contents:** [What it is](#1-what-it-is) · [Booking a ticket](#2-booking-a-ticket) · [No seat is sold twice](#3-no-seat-is-sold-twice) · [Paying, cancelling and refunds](#4-paying-cancelling-and-refunds) · [Logging in](#5-logging-in) · [Running the box office](#6-running-the-box-office) · [Where the information is kept](#7-where-the-information-is-kept) · [What is only pretend](#8-what-is-only-pretend)

---

## 1. What it is

ticketd is a small ticket-booking website for a theatre group, made as a college project. It has two sides:

- **Customers** look at upcoming plays and events, and book seats.
- **The box office** (also called the admin) adds shows and keeps track of who booked and who paid.

You run it on your own computer and open it in a web browser.

---

## 2. Booking a ticket

```mermaid
flowchart TD
    A([Pick a show]) --> B[Choose how many tickets, up to 10]
    B --> C[Log in with your mobile number and a code]
    C --> D[Type your name and email]
    D --> E{Are there enough seats?}
    E -- Yes --> F([You get a ticket with a reference number])
    E -- No --> G([You are told there are not enough seats])
```

Show the reference number (it starts with `TK-`) at the theatre door and pay there.

Some shows can't be booked here. They may be sold through another website, or be listed for information only. You also can't book a show that has already started or been cancelled.

---

## 3. No seat is sold twice

Imagine only one seat is left, and two people, Asha and Ravi, try to book it at the same moment.

The site deals with one booking at a time, like a single queue at a ticket window. Checking that a seat is free and taking it happen in one step, so nobody can slip in between.

```mermaid
flowchart TD
    A([One seat left]) --> B[Asha and Ravi both ask for it]
    B --> C[Asha's request arrives first: she gets the seat]
    C --> D[Ravi's request is next: no seats are left]
    D --> E([Ravi is told there are not enough seats])
```

If something goes wrong halfway through a booking, the whole booking is dropped. You never end up with a seat taken and no ticket to show for it.

---

## 4. Paying, cancelling and refunds

No money is paid on the website. People pay at the theatre, and the box office records it.

```mermaid
flowchart TD
    A([Booked, not yet paid]) -- Box office marks it paid --> B([Paid])
    A -- Customer or box office cancels --> C([Cancelled, seats go back on sale])
    B -- Box office cancels --> C
    B -- Box office marks it refunded --> D([Refunded])
    C -- If it had been paid, mark it refunded --> D
```

- You can cancel your own booking **only before you pay**.
- The box office can cancel any booking that is still on.
- **Refunded** is only a record that money was given back. It doesn't free the seats, so cancel the booking too if they should go back on sale.
- Cancelling a whole show doesn't cancel its bookings. The box office does that one booking at a time.

---

## 5. Logging in

### Customers

Enter a 10-digit Indian mobile number, then a 6-digit code (often called an OTP). There is no password. No text message is really sent: **the code is always `123456`**.

### Box office

Go to `http://localhost:8080/admin/` on the computer running the site, and use the demo login:

| Box | What to type |
|---|---|
| Admin phone | `9000000000` |
| Password | `demo1234` |
| OTP | `123456` |

The same login is shown on the login page. The password is set back to `demo1234` every time the site starts, including on data saved by an older version.

After 5 wrong tries, the box office login pauses for 5 minutes.

> **Keep in mind:** these details are public. Anyone who can reach your site can use them, so don't put real people's information in it.

---

## 6. Running the box office

| Page | What you can do |
|---|---|
| **Dashboard** | See upcoming shows, how many bookings there are, how many are unpaid and how much has been paid. |
| **Shows** | Add, change, hide or cancel shows, and set the price and number of seats. |
| **Venues** | Add or change the places where shows happen. |
| **Bookings** | Find a booking by reference, name or phone number, and mark it paid, refunded or cancelled. |

---

## 7. Where the information is kept

Shows, venues and bookings are saved in one file, `ticketd.db`, on the computer running the site. Closing the site doesn't erase them.

- **To back up:** stop the site and copy that file somewhere safe.
- **To start over:** stop the site and delete the file. This erases all bookings.

---

## 8. What is only pretend

- **Payments:** no money moves through the website.
- **Text messages:** none are sent.
- **Login details:** the code and the box office password are fixed demo values.
- **Shows:** the ones you see at first are made-up samples.

To set the site up, see the [main guide](../README.md). For step-by-step instructions, see the [user guide](../windows/USER%20GUIDE.txt).
